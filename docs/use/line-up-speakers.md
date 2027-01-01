<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Line up speakers while listening

[Using Convolver](README.md) · [Convolver's window](plugin-window.md) · [Crossovers, Bypass and Mix](crossovers-and-bypass.md)

For anyone whose Convolver outputs feed separate drivers or speakers: how to
mute, trim, delay and invert each one in the plug-in's window while music or a
measurement plays, without editing the `.cfg` and loading it again.

**In short:**

- Choose **Show: Speakers** (named **Outputs** while no output has a name).
  Each output has a row with its level, **Mute** and **Solo**.
- Click a row to select it. The **Adjust** box under the rows sets its
  **Trim**, **Delay**, **Polarity** and **Name**. You hear each change at once.
- The settings only make a speaker quieter, later or inverted. They never
  route sound and never take a speaker above the level the filter gives it.
- They belong to the output's number, stay when you load another filter, and
  are saved with the project.
- **Save Aligned Copy…** writes them into a new `.cfg`, for another program or
  instance to play.
- If a tweeter is connected directly, tick **Never play unfiltered sound**.

**Status:** the window with these controls is on macOS (VST® 3 and Audio Unit)
and Windows (VST3). On Linux the VST3 plug-in's window lists the settings that a
project or preset holds and can clear them all, but cannot change one
([on Linux](plugin-window.md#on-linux)). LV2 plays them and has no control for
them ([limitations and open work](../../TODO.md#documented-limitations)).

## Before you start

1. Turn the amplifiers down. Load the crossover, and check that Convolver's
   window names it and reports no problem.
2. Choose **Speakers** (or **Outputs** if the speakers have no names yet).
3. If any driver is connected directly to its amplifier, tick **Never play
   unfiltered sound**. Bypass is then silent and Mix adds nothing
   unfiltered, whatever the filter
   ([why it matters](crossovers-and-bypass.md)). Keep the host's own bypass
   alone: it can go round Convolver.

## 1. Find each speaker

<img src="images/window-outputs.png" alt="Outputs in the Audio Unit. Out 1 is selected and its meter is moving. Mute and Solo sit beside each output." width="560">

1. Play music quietly and tick **Solo** on one row. Only that output plays.
2. Hear which speaker it is. If nothing plays, look at the row's level: when it
   moves, Convolver is sending sound, and the fault is after it.
3. Click the row, type what it is in **Name**, such as `Left treble`, and press
   Return. The name is used in the rows, the plot, the messages and the log.
4. Untick **Solo** and go on to the next row.

Solo stays on when you close the window or load a filter, and an export made
meanwhile holds only the soloed speakers. So the window says it in every view
until you press **Clear Solo**. A reopened project starts with no solo.

## 2. Set level, time and polarity

Select a row and use the **Adjust** box:

| Control | What to type or choose | Notes |
| --- | --- | --- |
| **Trim** | −24 to 0 dB, in steps of 0.1 | Only lowers. To raise one speaker by 2 dB, lower the others by 2 dB and raise [Gain](plugin-settings.md#settings), in Manual, by 2 dB |
| **Delay** | 0 to 50 ms, or the same in samples: choose the unit beside it | Plays in whole samples, and the other unit is shown beside the box. To play one speaker earlier, delay the others. Sound travels about 0.343 m in 1 ms |
| **Polarity** | **Normal** or **Inverted** | Inverted turns the signal upside down at the same level |

Press Return, or move to another control, to set what you typed; Escape puts
the old value back. A value out of range is refused, and the line under the box
says what the range is.

A usual order for a crossover, with a measurement microphone:

1. Solo each driver in turn and measure its level and arrival time where you
   listen.
2. Trim the louder drivers down to the quietest one.
3. Delay the drivers whose sound arrives first until all arrive together.
4. Solo two neighbouring drivers together. Invert one and look for the deepest
   dip where they cross over: the deeper it is, the better they are lined
   up. Then set it back to **Normal**.

**Response** draws each speaker with its trim, delay and polarity, and a muted
one faintly. In a wide window, tick **Speakers beside Response** at the end
of the **Show** bar to watch the curves as you change them
([how it works](plugin-window.md#speakers-beside-response)).

## 3. Keep a speaker silent

**Mute** silences one speaker, under Convolver's Bypass too. It is saved with
the project and stays when you load or reload a filter, so mute the tweeters
before you try a new crossover and unmute them once it looks right. While
anything is muted, the **Speakers** button carries a dot, and its tooltip names
the muted speakers.

Convolver never makes a speaker louder while a new filter is on its way: unmute
one or raise its trim just after choosing a file and it waits for the new
filter, for up to three seconds. The window says so meanwhile.

## 4. Take the alignment to another program

The settings live in the project. To play the same alignment in a player that
reads `.cfg` files, or in another project, put it in a `.cfg`:

1. Open the menu of **Choose Filter** (on Windows, its arrow) and choose
   **Save Aligned Copy…**. It is dimmed until a `.cfg` plays and a trim, delay
   or polarity is set. A reopened project knows its filter but not the file: choose
   the `.cfg` again first, and the settings stay.
2. Keep the folder that the dialog offers, because the copy names the same IR
   files as the original, and change the name if you like (`main aligned.cfg`).
   Convolver never replaces a file: a name already taken is refused.
3. Choose **Use the Copy** to go on with the copy here, or **Not Now** to leave
   everything as it is.

The copy is the original text with only the output delays and gains changed, so
its comments and layout stay. A `.cfg` cannot hold a mute, so a muted speaker
plays when the copy is used elsewhere, and the message names it.

If left and right have different trims, delays or polarities and
[Width](plugin-settings.md#width) is active, set it to **100% (As recorded)**
before choosing the copy. Otherwise Width would mix the channels after the
adjustments instead of before them. Convolver lets you save the file but
keeps the original playing until you can switch without changing the sound.
Leave Width at 100% for as long as you use the copy. With one side inverted,
for example, a Width of 0% removes what left and right share, such as a voice
in the middle. To use another Width, keep the original and its speaker settings.

If an inversion cancels one in the original, the copy may now qualify
for [Match loudness](plugin-settings.md#match-loudness). If prompted,
clear Match loudness before choosing the copy so its level stays the same.

**Use the Copy** sounds the same, but for a short fade out and in. The copy
holds the alignment, so **Trim**, **Delay** and **Polarity** go back to
neutral. Names, mutes and **Never play unfiltered sound** stay. In Auto and
Clip-safe, **Gain** changes to Manual at the gain that was playing, because
those modes would work out another for the copy. The original has no alignment
in it: if you choose it again, set the speakers again.

Choosing the copy later with **Choose File…** does the same while the settings
it was made from are still set, so an alignment never applies twice. Where that
cannot be done without changing the sound, the copy is refused, what plays
stays, and the message says what to do first. That is so while you compare two
filters, while Bypass or Mix lets unfiltered sound through, when a
configuration list or a preset of two filters holds the copy, and in LV2,
where the copy plays in a new instance. A preset of the copy from the host's
own menu also puts the settings back to neutral, but plays at the preset's Gain.

A configuration list, an IR file, and a `.cfg` that has changed since it was
loaded cannot be copied.

## 5. Start again

**Reset Alignment…** clears the selected speaker's mute, trim, delay and
polarity, and **Reset All Alignment…** clears every speaker's. Both first say
what they will remove and which speakers they will unmute. Names stay.

## When the filter changes

The settings describe the speaker wired to each output, so they stay. If a new
filter feeds its outputs differently, a message lists the settings and asks you
to check them. Settings for outputs that the new filter does not have are kept
for a filter that does.

A project or a preset saved from the plug-in brings its own settings. A
filter file, or a preset made by `convolver-preset`, holds none and leaves
yours alone. If a project or preset lifts a mute or unticks **Never play
unfiltered sound**, the window says so until you press **Show Speakers** or **OK**.

**An older Convolver.** Releases up to 1.4.99 cannot read a project saved with
any of these settings: they play silence, and saving the project there loses
its filter. Update Convolver on every computer that opens the project.

## Check that it worked

- Each row lists what is set, such as `−3.0 dB, 0.46 ms (22 samples), inverted`,
  and no row says it is silent unless you muted it.
- No speaker is soloed: **Clear Solo** is grey.
- Save the project and reopen it. The rows read the same.

If a speaker stays silent, see
[a plug-in plays silence](troubleshooting.md#a-plug-in-plays-silence). To use the
same alignment in a player that reads the `.cfg`,
[save an aligned copy](#4-take-the-alignment-to-another-program).

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
