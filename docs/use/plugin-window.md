<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Convolver's window

[Using Convolver](README.md) · [How the plug-ins behave](plugins.md)

On macOS and in VST® 3 on Windows, the window shows the active filter, any
problem with it, what the filter does to the sound (**Show: Response**),
each output's level, with controls to
[mute, trim, delay and invert it](line-up-speakers.md), and the current
[settings](plugin-settings.md). After a failed change, check **Still
playing** before adjusting the filter. **Fix** tells you what to try next.
**Show: Details** has the host's values; expand **Technical details** there
for paths and routing.

On Linux the VST3 plug-in has a smaller window ([on Linux](#on-linux)):
the filter, any problem with it and the settings. The LV2 plug-in has
none: use the [host's controls](first-sound-in-a-host.md#on-linux).
On Windows, the [REAPER and Audacity checks](../project/host-compatibility.md#windows-hosts)
covered the rearranged window in 1.4.53. With 1.4.53 and earlier, see the
[REAPER notes](plugin-hosts.md#reaper) before using Escape to cancel an edit.

Contents: [opening it](#opening-the-window) · [what it shows](#what-the-window-shows) ·
[in VST3](#in-vst3) · [on Windows](#on-windows) · [on Linux](#on-linux)

## Opening the window

The Audio Unit and the VST3 plug-in offer hosts a window of their own
(the VST3 plug-in's [on Linux](#on-linux) is a smaller one). Hosts that show plug-in
views open it from the plug-in's slot; if a host shows its generic sliders
instead, choose the plug-in's own view in the plug-in window, where the host
offers the choice. GarageBand opens it from the plug-in's button in the
track's Plug-ins area; REAPER and Audacity open the VST3 plug-in's window
when you add the effect or click its name in the effects list. Both formats
show the same window, and the VST3 plug-in on Windows shows it too, with the
differences listed after the description.

<img src="images/garageband-generic-controls.jpg" alt="GarageBand showing its own generic controls for Convolver instead of Convolver's window: Gain, Gain mode, Mix and Latency, and a Status line reading Filter loaded: 44100 Hz, 2 in, 2 out." width="470">

A host's generic controls, as above in GarageBand, set the same Gain, Gain
mode, Mix and Latency, and show the Status parameter, but not the filter's
description, the problems area or Choose Filter: switch to the plug-in's own
view to choose a filter.

The first window opens 560 points wide and 640 tall (on Windows, units of
1/96 inch, larger at higher display scaling); later windows open at the
size you last dragged one to, made smaller where needed to leave room for
the host's own window frame on the screen the host's window is on. Where
macOS runs the plug-in in another process, as
[GarageBand](plugin-hosts.md#garageband) does, you cannot resize the window
and it always opens at the first size. After that the window
changes size only when you or the host resize it: nothing it shows makes
it grow or shrink. The top line, with **Bypass**, stays at the top, and
Gain, Gain mode, Mix and Latency stay at the bottom. Between them,
Response, Speakers, Reverb or Details scrolls when it holds more than fits, with a
scrollbar in view, and each keeps its place when you switch to another.
Its text fades out at the bottom while there is more below, and at the top
while there is more above. With high contrast on, and in some older Windows
hosts, a line marks the edge instead.

Where the host lets you resize a plug-in's window, drag its edge to make it
as wide and as tall as you like. The plot, the Routing table and file names
take the extra width. Messages, notes and Technical details, with the
buttons beside them, stay as wide as in the smallest window (lines of
about 75 characters), and the Gain, Mix and Latency rows keep their
controls and values together, so a wider window is never harder to read.
Buttons keep their size. A taller window gives the room to the plot. A shorter window takes height
from a problem's explanation first, which keeps what still plays and the
fix in view (a reason too long for the window keeps three lines, and you
scroll the explanation for the rest), then from the plot, which is never cut
at the edge: where the whole of it would not fit under a long problem,
**Scroll down for the plot, or make the window taller.** stands in its place.
At close to the least height, a long problem can leave less room than the
plot needs, and you scroll to see it a part at a time.
In a VST3 host the window cannot
be made narrower than 560 or shorter than its least height, which depends
on the system's text size, not on what the window shows. A host that keeps
the window smaller than that still lets you reach everything: the window
scrolls under the top line, and sideways when it is narrower, with Bypass
always in view. REAPER on Windows does otherwise: it puts
[scroll bars of its own](plugin-hosts.md#reaper) around the window. In a very narrow window the filter's name, the **Previous**
and **Next** arrows (the menu has them too), then the status (which the
problems area also gives), then Choose Filter make way for Bypass, and come back as the window widens. A size the host or the screen limits the window to is not
remembered for the next one.

## What the window shows

<img src="images/window-reaper-stereo.jpg" alt="Convolver 1.4.53's window in REAPER on macOS playing the configuration list echo-48k-repeat-96k.txt at 48000 Hz: on the top line Choose Filter, the list's name, Active with a green tick, and Bypass; under it 2 in to 2 out, 48000 Hz, 900.0 ms long; Show: Speakers selected, with Peak −24.1 dBFS on Out 1 in 11 s; no samples over full scale, and Clear Peaks; Out 1, Front left, fed by In 1, and Out 2, Front right, fed by In 2, each at −24.8 dBFS now, peak −24.1 dBFS; then Gain Manual at 0 dB, Mix at 100% wet, and Latency 0 frames with no added delay" width="560">

The picture shows 1.4.53's window. Since then the bar under the filter's name
has gained **Response** and **Reverb**, **Previous** and **Next** have joined
the top line, Speakers has more controls, and Latency has become a small grey
line with **Report filter's delay** beside it. From the top, the window has:

- **The top line**: **Choose Filter** (below), the filter's name, the
  status, and in VST3 the **Bypass** checkbox at the end. The name: for a named preset, such as one
  made with [`convolver-preset`](presets.md), it is the preset's own name
  (`Stereo echo`), whether the preset came from the host's preset menu or
  from **Choose Filter**, and the file it was made from is named in the
  technical details (`Filter source: impulse.wav, from …`). Otherwise it is the
  name of the file that plays, with its extension (`Living room 48k.cfg`),
  so the kind of filter shows too. Choosing an IR file or `.cfg` directly
  shows that file's name and drops the name of the preset before it. A
  long name loses its middle, never its extension; hold the pointer over
  it for all of it. The project keeps the preset's name with the filter,
  and the file's name too (the Audio Unit beside its preset name, VST3 in
  a small record of its own that the host keeps with the project and its
  presets), so both are still there after reopening the project, but not
  the file's folder: see
  [loading a filter](plugin-filters.md#loading-a-filter). A preset
  the host saves through its own preset menu keeps the name of the preset
  that was loaded, if any, not the name the host gives it. A project saved
  by an earlier Convolver, or a preset that holds no name (such as a VST3
  preset made by an earlier `convolver-preset`), shows the filter file's
  name saved with it, or "Saved filter (no name)" without one, unless it holds
  the same filter that already plays, which keeps its name. An empty instance
  reads "No filter loaded", and the box below it offers
  [two ways to start](#with-no-filter-loaded).
- **The status**, on the top line after the name, describes this instance.
  It keeps the same place and width for each of its usual words
  (Waiting for host, Active, Bypassed, Loaded and the rest), so a change
  between them never moves the name or Bypass; only the rare "Status
  unavailable" widens it while it shows.
  A ready filter shows **Active** in VST3 and **Loaded** in the Audio Unit.
  Check the host's power button to see whether you can hear the Audio Unit.
  A host can bypass it without telling it, so the badge can still say **Loaded**.
  When Convolver receives the bypass command it shows **Bypassed**.
  If a new choice fails while the previous filter still works, the badge
  stays **Active** or **Loaded** and the host's Status parameter records the
  failed load. A filter loaded before the host has sent its audio
  settings shows **Waiting for host**; a kept filter that does not suit the
  host's sample rate or channels shows **Mismatch**; a filter that suits
  the host but plays no sound, with no dry signal from Mix, shows
  **Silent**; and a refusal with
  nothing left to play shows **Load failed**, as the Status parameter does.
  The symbol is coloured for Active or Loaded (green), Load failed (red), and Audio
  fault, Mismatch and Silent (orange, Silent with the warning symbol); the
  word is in the ordinary text colour, so it
  reads at any tone. Waiting for host is plain. Active, Loaded and Waiting for host
  turn orange when their own message reports a problem (a Gain mode with no gain for
  the filter while the dry signal is heard, speaker labels that
  differ), and Active or Loaded then shows the warning symbol (a triangle on macOS,
  a filled dot on Windows), so a problem is never shown in green; a refused file does not change them, as the
  problems area says it in red. Hold the pointer over the
  word for what it means and when it clears.
- **Choose Filter**, at the start of the top line: one menu with every
  file action, so the window has one button for them. (On Windows it is a split button:
  its main part is Choose File…, and its arrow opens the menu.) While
  **Auto-Reload While Window Is Open** is ticked for a loaded file, a single-line
  note at the end of the filter's description (below) names the file it
  watches (`Reloads when room.cfg changes.`). Only a long file name is
  shortened there; the full one is on hover and for screen readers.
  **Choose File…** opens the file dialog for an IR file, a `.cfg`, a
  configuration list or a Convolver `.vstpreset`
  ([a preset in the window](plugin-filters.md#a-preset-in-the-window)); dropping the file anywhere on the
  window does the same. Select or drop
  [a left and a right file](plugin-filters.md#a-left-and-a-right-file) together to load them as
  one filter. The Audio Unit reads sound files with macOS's own reader, so
  it needs nothing installed beside it: WAV, AIFF, CAF, W64, RF64, FLAC and
  the other formats macOS reads, and headerless `.pcm` or `.raw` filters
  named in a `.cfg`, as the command-line tool reads them. (A `.pcm` or
  `.raw` file is read through a header only if it starts with one of the
  usual container markers, such as `RIFF` or `FORM`; a headerless one is
  refused if chosen directly, since only a `.cfg` gives its rate and
  channels.) A list chooses its
  entry by the host's rate and channels, as the command-line tool does.
  The status and the problems area then say whether it plays and, if not, why,
  naming the file. A file that does not suit the plug-in leaves the
  previous filter playing; if no filter was playing, the plug-in stays
  silent, as for a first preset that does not fit. Either way the project
  then saves the outcome: the filter that plays, with the failure noted.
  An accepted file also becomes the plug-in's current preset, named after the
  file, and Convolver tells the host the project has changed. What the
  host does with that differs: most mark the project unsaved. A host that
  cannot be told (Audacity 4.0.2) is shown a change of Latency that keeps
  its value instead, so that it stores the new filter; this is checked in
  Audacity 4.0.2 on macOS ([in Audacity](audacity.md)).
  The
  file is read and the filter prepared before the window responds again,
  so a very long filter can make the window (and the host) pause for a
  moment. The file dialog opens as a sheet on the window that holds
  Convolver (the host's own window, in a host that runs Convolver in its
  own process) and takes typing at once. Closing
  Convolver's window while the file dialog is open closes
  the dialog too, and nothing is loaded. GarageBand runs plug-ins in a
  sandbox that never lets them read the Downloads or Desktop folder, so a
  filter or preset chosen there is refused: the window says so and asks
  for a copy in your Music folder
  ([GarageBand](plugin-hosts.md#garageband)). Where another sandboxed host
  refuses a file, the explanation gives the system's reason. A preset
  carries the filter inside it, so a preset in a folder the host reads
  does not depend on the sandbox letting Convolver read the original
  files; its rate and channels must still fit.

  The rest of the menu:

  - **Choose Folder of Rates…** loads a folder that holds one filter at
    several sample rates, as dropping the folder does
    ([a folder of sample rates](plugin-filters.md#a-folder-of-sample-rates)).
  - **Previous Filter File** and **Next Filter File** do what the two arrows
    beside Choose Filter do.
  - **Try an Example**, a submenu of nine examples: Echo, Ping-pong, Small room, Concert hall, Cathedral,
    Reservoir (stereo only), Reverse swell, Telephone and Identity, each with what it does to the sound
    ([try an example](first-sound-in-a-host.md#try-an-example)). Each is a
    [configuration list](plugin-filters.md#configuration-lists) for 44100
    to 96000 Hz, mono and stereo, so the plug-in plays the entry for the
    host's rate and channels. One loads as Choose File… loads a list, and
    the project saves it as any chosen filter, but it is not added to
    Recent Filters, and the file dialog keeps the folder it last showed.
    The examples never change, so Reload and Auto-Reload are dimmed while
    one plays. See [where the files are](first-sound-in-a-host.md#where-the-examples-are).
    If no lists are available, **Try an Example** is dimmed
    and names the folder it checked, or says **Folder unavailable** if
    it cannot locate the folder. After [installing the examples](install.md#copy-a-plug-in-by-hand),
    reopen **Choose Filter** to check again.
  - **Reload** reads the file again, for example after changing it in DRC,
    REW or a text editor; the item names the file (`Reload room.cfg`). It
    works for a file loaded in the window since the host opened the
    project: a reopened project saves the filter, not the file, so Reload
    is dimmed until a file is chosen again.
  - **Auto-Reload While Window Is Open** (ticked when the window opens) does
    the same by itself while the window is open, as described below.
  - **Save Aligned Copy…** writes the `.cfg` that plays to a new file beside it
    with the trims, delays and polarities set in Speakers, and offers to use
    it. It is dimmed, and says why, when none of them is set or no `.cfg` has
    been chosen since the project was opened
    ([take the alignment to another program](line-up-speakers.md#4-take-the-alignment-to-another-program)).
  - **Compare With Another Filter…** and **Compare With No Filter** add a
    second filter to switch to. With two, the first reads **Add Filter to
    Compare…** and adds more, up to eight. The menu then also names, marks and
    removes them, **Choose File…** reads **Replace This Filter…**, and after a
    removal **Put Back** undoes it. An item that does not apply is dimmed and
    says why: in its tooltip on macOS, in the item itself on Windows and Linux
    ([compare two filters by ear](compare-two-filters.md)).
  - Under **Recent Filters**, the filter files last loaded in a Convolver window, in
    any host or format (up to ten, newest first, each with its folder's
    name, or with as many folders as tell apart files that would otherwise
    read the same, such as an installed example and a downloaded copy; hold
    the pointer over one for its full path), leaving out files that are no
    longer there. Choosing one loads it as Choose File… does;
    **Clear Recent Filters** empties the list. The list is a small text file,
    `recent-filters.txt`, never in the project: on macOS in
    `~/Library/Application Support/Convolver/` and on Windows in
    `%LOCALAPPDATA%\Convolver\`, or beside the
    [Convolver log](plugin-status.md#the-convolver-log) when `CONVOLVER_LOG`
    names one. Convolver skips damaged names. If reading the current list
    takes more than 1 MiB, Convolver logs the problem and leaves the file
    unchanged. Move it aside to start a fresh list.
    On macOS, Convolver 1.2 and earlier kept the list with the log.
    The first window to read that old list moves it. If it cannot read
    the old list, it starts empty and removes the old file when it
    successfully saves the new one. A sandboxed macOS host gives
    Convolver its own home folder inside `~/Library/Containers/`, so that
    host keeps a list of its own. A sandboxed host may refuse to read a file from the list that
    it allowed through the file dialog; the explanation then gives the
    system's reason, and Choose File… works.

  With Auto-Reload on, the version before an edit is kept, so that you can
  switch between the two
  ([compare a file before and after an edit](compare-two-filters.md#compare-a-file-before-and-after-an-edit)).

  **Auto-Reload While Window Is Open** works even behind other windows.
  Convolver records each file’s size, modification time and identity
  before reading it, so the first background check can detect an edit
  made during or just after loading. A file replaced by another of the
  same size and time, as a copy that keeps the original's time can be,
  is noticed too, on drives that number their files (not FAT or exFAT
  memory cards, nor some network drives). A change of permissions or
  tags alone is not an edit. A program that rewrites a file in place and
  then sets its old size and time back is not noticed: press **Reload**. Turning Auto-Reload back on starts a fresh check.
  Use **Reload** to pick up edits made while it was off.
  Once a second it checks the file and, for a `.cfg` or list, the files
  that make up the filter that plays (for a list, the lists and
  `.cfg` files it reads and the IR files of the entries it keeps, not those
  of entries it never uses, which need not be installed), and reloads once a
  change appears in two successive checks. Slow drives can delay the
  reload. Waiting for the second check makes it less likely to
  read a file still being written, but cannot rule it out: a program that
  pauses while writing, or writes a filter's files one after another, can
  still be caught part-way. A script or tool that writes filters for
  Convolver should write each file under a temporary name in the same
  folder and then rename it over the old one, so the file is only ever
  seen whole, and rename all of a filter's files at the end, together.
  When a `.cfg` or list is edited, or a symbolic link points to a new
  file, Convolver reloads it even if a file it named before has gone, and
  reads the files it names now. A file that has gone, with nothing else
  changed, is not reloaded. If a file is missing or Convolver cannot load
  the new filter, the current filter keeps playing. Press **Reload**
  once the file is ready. A filter the host has restored since
  (a preset, an undo) is not replaced by a reload. Each reload tells the
  host the project has changed, as choosing the file does. A reloaded list
  is kept whole: an edit to an entry that is not playing is saved with
  the project and plays once the host's sample rate and channels call for
  it, and an entry that plays and has not changed plays on, its tail
  unbroken.
- **Previous and Next**, two small arrows after Choose Filter, load the
  previous or the next filter in the folder of the one that plays. After a
  step, the end of the line under the name says where you are
  (`5 of 24 in Reverbs · 2 skipped`), and for the skipped ones, which and why
  when you hold the pointer over it. They stay in place, dimmed when
  there is nothing to step through: hold the pointer over them for the reason
  ([stepping through a folder](plugin-filters.md#stepping-through-a-folder)).
- **The filters compared**, only while you compare: a question, the
  **Match levels** box, and for each filter a button that plays it, or
  **✓ Playing** on the one you hear, with a line under each that says how it is
  matched ([compare two filters by ear](compare-two-filters.md)). The line
  below it then also says what to do first, or why something could not be done.
  With more than two filters, **Compare with…** under the one that does not play
  chooses which of the others is there; on Linux the Choose Filter menu has the
  same choices ([compare more than two](compare-two-filters.md#compare-more-than-two)).
  On macOS and Windows, **Start Blind Test** hides which is which
  ([choose without knowing](compare-two-filters.md#3-choose-without-knowing-which-is-which)):
  the names, the levels and Response stay hidden until **Reveal**.
- **The filter in one line**, under the top line (blank with no filter):
  `2 in → 2 out · 48000 Hz · 1.37 s long`, then the speakers its outputs
  are labelled for, when the filter names them. Hold the pointer over it
  for the length in taps. For a list with several sample rates it also says how
  many (`48000 Hz, 1 of 4 rates`). These are the filter's values; Host and signal
  (in Details) gives the host's, which need not be the same: a filter made
  for 2 inputs on a host track with 6, say. On **Mismatch**, the line starts
  with **Filter**. When the sample rate rules out every entry in a list,
  the problems area suggests up to three rates that fit the track's channels
  before listing the entries. Convolver keeps the list and tries it again
  when the host next starts the plug-in. The watch note, while
  Auto-Reload is on, sits at the end of the same line, so turning it on or
  off moves nothing; after a step through a folder, your place in the folder
  is there instead. While Bypass is on and a speaker is adjusted, the
  note there says that the alignment still applies.
- **Show: Response · Speakers · Reverb · Details**, a bar under the
  filter's line that chooses what the lower part of the window shows; a
  problem arriving or clearing never moves it. The first window opens on Response; after that,
  each window opens on the one shown last, in any Convolver window the
  host has open. While samples have gone over full scale, Speakers'
  button carries a warning sign, and while a speaker is muted a dot, so both
  show from the others too; its tooltip says which.

  <a id="speakers-beside-response"></a>**Speakers beside Response**, a check
  box at the end of the bar, puts Speakers in a column to the right of the
  plot, so that you can watch the curves and the levels while you adjust a
  speaker. It is there once the window is wide enough for both, about 1,070
  points, and is called **Outputs beside Response** while no output has a name.
  The bar then offers Response, Reverb and Details, and Speakers' sign is on Response's
  button. The speaker you choose in one is chosen in the other, except one
  that no input reaches, which has no curve. When the window gets too narrow,
  Speakers is a view of its own again and comes back beside the plot when you
  widen it. The next window remembers the box.
- **The problems area**, under the Show bar, with a line below it to set it
  apart from Response, Speakers, Reverb or Details, shown only when there is
  something to say and gone again once resolved, so normal playback leaves
  no empty gap. It shows the problem whole, in a box with a symbol: red with
  a cross for a refused file, Load failed or a plug-in that gives the window
  no report (Status unavailable), orange with a warning triangle
  for Mismatch, Silent or an Audio fault (the colour of the status beside
  it), and blue with an "i" for a notice; the words always say it too.
  When the newest file was refused, its first line names it
  (`Could not load “broken.wav”.`, also while a kept filter waits for
  settings that suit it), distinct from the watched file the description
  names. A refusal's box is red even if the status is green. While a speaker is
  soloed, a notice in Response, Reverb and Details names it and offers **Clear
  Solo**. When a project, a preset or a new filter changes what your speaker
  settings do, a warning says how and offers **Show Speakers**. A plain notice
  sits in the same place (for example, Bypassed's explanation when there is no dry signal, as
  with most crossovers, or before the host sends its audio settings; ordinary
  dry-path bypass uses the Bypass checkbox and Bypassed status alone, while
  Status and Copy Diagnostics still say that the input plays unfiltered; see
  [bypass](plugin-settings.md#bypass)). The text under the first line
  scrolls, with a scroll bar in view, when it is longer than about a dozen
  lines or than the window has room for, and can be selected
  and copied; the window refreshing as audio plays never changes it, nor
  the box's size. It explains as the log does, in parts:

  | Part | What it says |
  | --- | --- |
  | Problem, in bold, first | What went wrong, naming the file or the values that differ |
  | What plays | What you hear now: the previous filter, silence, or the dry signal Mix lets through |
  | **Fix** | What to do, the most likely fix first; before the cause, so it shows without scrolling |
  | Cause | Why, in the host's terms, naming files by name (the full path is under Technical details) |
  | Note | In smaller text: the host or design limit behind it, and when the status clears |

  When a button carries out the fix, it is in the box and
  highlighted: **Choose File…** when a different filter puts it right,
  **Copy Diagnostics** for a fault in Convolver itself, or **Step Through
  Them**, with **Choose File…** beside it, for a folder that holds several
  filters. A screen reader
  announces a new problem once, as it appears.

  **Could not load** names the file or preset you chose. **Still playing**
  names the filter that remains active. If it comes from a list, **From**
  names the list. On macOS, **Could not load** and **Still playing** both
  use the normal text colour in semibold. For example, after choosing a
  44.1 kHz filter in a 48 kHz project you might see these three lines.

  > Could not load “echo-44100-stereo/filter.cfg”.\
  > Still playing “echo-48000-stereo/filter.cfg”\
  > From “echo-48k-repeat-96k.txt”.

  The folders tell the two files apart. If reloading the same file fails,
  the last loaded version keeps playing. If the filter is bypassed, silent
  or waiting for the host, or you hear only the dry signal, the problems area
  explains what you hear instead.

  The red box gives the reason in bold (“The new filter is for 44100 Hz.
  REAPER is running at 48000 Hz.”) and the quickest fix (“Choose a filter
  made for 48000 Hz.”). For a channel mismatch, the fix depends on the track.
  A stereo track takes a mono, stereo or true-stereo filter. On a mono
  track, choose a mono filter or put Convolver on a stereo track. If
  macOS prevents GarageBand from reading Downloads, the box tells you
  where to copy the filter folder.

  When the settings the refusal named
  (the rate, the channels, or both) have changed since, the fix answers the
  settings the host has now, so the box leaves the cause out, and its
  reason says what the host had then
  (`The filter has 4 inputs and 4 outputs, and the host gave the plug-in 2
  inputs and 2 outputs at the time; the host's settings have changed
  since.`). Open
  **Technical details** for the whole explanation (its **Failed load
  details** line) and routing alternatives, or use **Copy Diagnostics**. Accepting another filter clears the refusal in
  that window. Other instances keep their own selection and messages.

  <img src="images/window-refused-rate.jpg" alt="Convolver 1.4.53's window in REAPER after choosing a 44100 Hz filter.cfg at 48000 Hz while the configuration list echo-48k-repeat-96k.txt plays: the badge stays Active, and a red box reads Could not load “echo-44100-stereo/filter.cfg”. Still playing “echo-48000-stereo/filter.cfg” From “echo-48k-repeat-96k.txt”. The new filter is for 44100 Hz. REAPER is running at 48000 Hz. Fix: Choose a filter made for 48000 Hz, with a Choose File… button; Speakers shows both outputs with their peaks" width="560">

  The badge stays Active because the list’s 48 kHz entry keeps playing.

  On a mono track in GarageBand, a stereo preset needs two channels but
  gets one. Convolver stays silent and offers **Choose File…**.
  The **Fix** reads “Put Convolver on a stereo track, or load a filter
  made for 1 input and 1 output.” In other hosts, check the track or
  routing settings for stereo input and output.

  While a filter simply plays,
  there is no message: the name, the description and Speakers say what plays.

  <a id="with-no-filter-loaded"></a>**With no filter loaded**, the box is
  blue and says “Choose a filter to start.”, with **Choose File…** and
  **Try an Example** side by side. **Try an Example** opens the same nine
  examples as the submenu of **Choose Filter**. The text says what plays
  until then, and that you can drop a filter's file on the window. If a
  first filter is refused, the red box has both buttons too.

  <a id="when-convolver-runs-late"></a>**When Convolver runs late.** If three or more blocks within ten seconds take longer
  than the host's largest block lasts, and there is nothing else to say, a blue notice
  says that the sound may have clicked and suggests a larger **Latency**, or
  closing other programs when Latency is already at its largest. It goes
  after ten seconds without a late block, or at once when you press **Clear
  Peaks** in Speakers, load another filter or the host starts the plug-in
  again. A stray late block needs nothing done, so it brings no notice.
  **Processing time**, in Details, counts every one since the figures last
  began.
- **Response**: a plot of what the playing filter does, from the chosen
  input to each output it reaches, and one finding about the selected
  speaker under it. Convolver analyses the filter in the background while
  Response is shown, at low priority and never on the audio thread, so
  the plot reads "Analysing …" for a moment after a filter loads; the
  sound is not affected, and leaving Response stops the analysis. With no
  filter loaded there is nothing to choose, so the menus are left out.
  - **View:** chooses what the plot shows. **Impulse** is the response to
    a single click: when each speaker first sounds, its polarity and what
    follows; **Start** shows its first milliseconds and **Whole** all of
    it. **Frequency** is how much the filter boosts or cuts each
    frequency, in dB. **Phase** is the filter's timing at each frequency,
    with group delay. **Decay** is the energy left after each moment, in
    dB; **Show Bands** adds the octave bands. **Routing** replaces the plot
    with a table of which inputs feed which outputs, with each route's
    gain and delay as the filter sets them (the window's Gain is not a
    route's). Hold the pointer over the menu for what each view is
    for. Until you choose a view, the window opens on Decay for a filter
    that sounds for more than half a second after its first arrival, such
    as a reverb, and on Frequency otherwise.
  - **Input:**, shown when more than one input reaches an output, chooses
    the input whose responses are drawn.
  - The legend above the plot names each speaker beside the colour and
    line pattern of its curve; choose one, or click its curve, to select
    it. Each curve also carries its speaker's name at its end, in the text
    colour after a short sample of the curve's line, so the plot reads
    without colour. The selected speaker's curve is drawn on top and the
    others fainter.
  - Frequency marks where two speakers cross over, and the selected speaker's
    largest boost and cut. A plot wider than about 700 points also marks those
    of the other speakers (up to four, the largest first; in a comparison,
    where the two filters differ most) and, under
    **Effective response**, lists in a corner what is set for each speaker,
    such as `Left treble: trim −3.0 dB, inverted`. A mark with no free place is
    left out.
  - **Plot options**, at the end of the first row, opens a menu
    (with the keyboard, press Space or Return on it). An item that
    does not apply to the view is greyed.
    - **Plot shows**: **Effective response** (the default) is the filter as
      each speaker receives it, at the gain it plays at with the current
      Gain and Gain mode, and with the speaker's own trim, delay and
      polarity, and in a comparison what matches the two filters (a muted speaker is drawn faint and marked `(muted)`);
      **Filter only** is the filter as designed, with its
      routing but nothing after it, the same numbers as
      [`--inspect --response`](command-line-checks.md#what-a-filter-does).
    - **Smoothing** (Frequency only) is 1/6 octave unless you choose
      otherwise; the finding under the plot names it.
    - **Show Cursor** is described below, **Show Difference** (Frequency)
      belongs to [two filters](#two-filters-in-response), and **Show Paths**
      (Frequency) draws each path when the filter has several to a speaker.
    - **Copy Data** copies the curves shown as tab-separated values with
      their units, for a spreadsheet, with the caption that says what they
      are. **Copied** (or **Copy failed**) then appears for two seconds, at
      the end of the cursor's line or, in Routing, beside **Plot options**,
      and VoiceOver announces the result. Narrator reads **Plot options**
      again but not the result: it drops what is said just after a menu
      closes.
  - Words appear directly under the plot only while what you hear differs
    from it: when the plot shows **Filter only**, while Bypass is on, and while Mix lets
    the dry signal through, with the level of each. They also say when some
    speakers have no curve, and that the plot leaves out **Width** while it is
    not 100%: what Width does depends on both inputs, and a curve has one.
  - With **Show Cursor** on, a line under the plot reads each curve's
    value where the cursor stands, such as `Cursor at 63.0 Hz: Out 1
    −1.8 dB · Out 2 −28.4 dB`. The line's room is always there, so
    showing it moves nothing. Click or drag on the plot to move it; with
    the plot focused, Left and Right move it one step (Shift for ten),
    Home and End go to the ends.
  - Under those, the finding about the selected speaker, in bold.
    - **Frequency** reads the curve at the smoothing the plot shows, so its
      levels are those of the curve and its Largest boost and cut marks; at another
      smoothing than 1/6 octave, **More about this filter** gives the
      1/6-octave reading too, the smoothing `--inspect --response` uses.
    - **Decay** says how long the sound takes to fade. “Fades by 60 dB in
      1.9 s.” is read from the curve: the time from the first arrival until
      it has fallen by 60 dB. A filter whose fade is cut off, or meets
      noise, before that gets an estimate from the part that can be measured:
      “Estimated decay time 1.9 s.” When neither can be relied on, as for
      separate echoes, it says so and why. The figures behind the sentence
      (T30, T20, EDT and the noise floor), and for an estimate the part of
      the fade it comes from, are in **More about this filter**.

    A suggestion follows after **Try:** where there is one, and a warning
    where the filter boosts the bass by more than 6 dB above its level
    between 200 Hz and 2 kHz, judged on the filter alone at 1/6 octave.
  - **More about this filter** opens the rest of what the analysis found,
    and **Decay times by band**, beside it, the decay times (EDT, T20, T30) for each
    octave band, or why one is not given. Opening either scrolls its first
    lines into view.

  The view, Plot shows, the smoothing and the other plot options, and
  whether Decay times by band is open, are remembered
  for the next window, in a file beside the recent files. More about this
  filter opens closed in each new window. For
  a screen reader the plot is a chart (an audio graph on macOS) named
  with its view and speakers, whose value is the summary of every curve
  and the cursor line, and whose description says what the curves are.
- **Speakers** (named **Outputs** while no output has a name, from you, the
  filter or the host): a row for each of the filter's outputs, with its level
  and controls that change that output alone.
  [Line up speakers while listening](line-up-speakers.md) shows how to use
  them. From the top:
  - The first line gives the loudest output's peak since then and how many
    samples went over full scale: `Peak −3.2 dBFS on Out 2 in 12 s; no
    samples over full scale`. When samples went over, the line is orange,
    after a warning sign, and the line at the bottom says what to do.
    **Clear Peaks**, at its right-hand end, clears the peaks, the count of
    samples over full scale and the Processing time figures in Details, and
    measures again from that moment. It changes neither the sound nor any
    setting. Use it after a change, such as a lower Gain, to see whether any
    new samples go over. Before audio plays, the line says the levels appear
    then.
  - <a id="input-peak"></a>Under it, the peak of what the host sends into the
    plug-in, before the filter and Gain: `Input peak −4.1 dBFS on In 1`. If the
    input itself goes over full scale, the line is orange after a warning
    sign. When it only reaches full scale, it says `at full scale, so it may
    already be clipped`: a recording clipped when it was made has such samples,
    and no setting here repairs them.
  - **Never play unfiltered sound**
    ([what it does](crossovers-and-bypass.md#never-play-unfiltered-sound)),
    **Clear Solo**, grey while nothing is soloed, and **Reset All
    Alignment…**, grey while nothing is adjusted.
  - A row for each output: its name and number (`Left treble · Out 5`; the
    speaker the filter labels it for, or the host's label when the filter
    names none and has as many inputs as outputs), its level now and its own
    peak, a level bar with a mark at the peak, **Mute** and **Solo**. The line
    below says what feeds it (`In 1 delayed 1 frame`), what you have set and
    why it is silent. Click a row, or reach its button with Tab and press
    Space, to select it; the speaker selected here is the one selected in
    Response. A long list scrolls by itself.
  - **Adjust**, for the selected row: **Trim**, **Delay** with its unit,
    **Polarity**, **Name** and **Reset Alignment…**.
  - One line for what matters now: why something you typed was refused, which
    speakers are soloed, that a filter just chosen is not heard yet, what to
    do about samples over full scale, settings that this filter does not use,
    or else what the levels measure. Hold the pointer over it for more: samples
    over full scale clip where the audio becomes fixed point (a sound card, a
    16- or 24-bit file), and Gain does not reach the unfiltered input that
    Bypass or a Mix below 100% plays, so if that input is over full scale,
    lower the level coming into the plug-in. When the input is over full scale
    as well as an output, the line itself says so.

  The levels are measured on the samples the host receives, after everything
  Convolver does (Theoretical peak, above, is the most the filter could
  reach); an output the host gives no channel for counts as silent. They
  start afresh when a filter loads, when the host starts the plug-in again (as
  it does after a change of Latency or of its audio settings), and when you
  press **Clear Peaks**. Just after a filter loads they include the previous
  filter's sound fading out. An output whose level is below −80 dBFS, or one
  the host has stopped sending audio through for a second, reads `no audio
  now`; one that has had none since the reset reads `no audio yet`. For a
  crossover this shows which outputs receive audio. The level falls 20 dB a
  second after the audio stops, like a peak meter. A two-in, six-out crossover
  without speaker labels shows **Outputs** and **Out 1** to **Out 6** even on a
  5.1 track.
- **Reverb**, for two settings that suit a reverb rather than a correction:
  - **Match loudness**, a tick box, and under it what it does to the filter that
    plays: "Old church.wav is turned down 27.9 dB to play as loud as the sound
    going in". A second line says what follows for Gain. Ticking it sets Gain
    mode to Manual and Gain to 0 dB, where the filter is as loud as its input;
    clearing it in Manual moves what it added into Gain, so that the sound stays
    as loud as it was. The note under Gain then says what Gain was. A filter that
    it does not match, such as a `.cfg`, keeps its Gain and Gain mode
    ([settings](plugin-settings.md#match-loudness)).
  - **Width**, a slider and a box like Mix's, labelled Mono, As recorded and Wide
    at 0, 100 and 200%. For a filter that it does nothing to, the row is dimmed
    and the line under it says why ([settings](plugin-settings.md#width)).
- **Details**:
  - **A first line** with the Convolver version (the release number; the
    Software line under Technical details also names the source revision
    of a build from a Git checkout), the instance (`Audio Unit #2`,
    as in the log) and the program that runs the plug-in, except when the host
    runs plug-ins in Apple's separate service, as GarageBand does (the Software
    line names that process).
  - **Rates in this list**, only for a configuration list or a folder of
    sample rates: a line for each file, with its sample rate, channels and
    length, and a tick at the one that plays.
  - **Host and signal**: the host's values and what plays, each a short value. The
    filter's own rate, channels, length and speakers are in its description, so
    these lines say what the host gives, which need not be the same. Hold the
    pointer over a line for what it means.

    | Line | What it says |
    | --- | --- |
    | Host audio settings | When the host's rate and channels suit the filter, one line: `48000 Hz, 2 in → 2 out ✓ matches the filter`. Before the host has sent its audio settings: `Not sent by the host yet` |
    | Host sample rate, Host channels | Otherwise a line each: the rate the host runs the plug-in at, and the inputs and outputs it gives it (`1 in → 1 out`) |
    | Routing | With a filter: which input feeds which output (`In 1 → Out 1`), with route gains such as `×0.5`; the first four paths, then how many more (Technical details, below, lists every output). `(mono filter on each channel)` or `(true stereo)` follows when Convolver chose that routing, and `bypassed` while the host bypasses the plug-in |
    | Tail | How long the output goes on after the input stops (the tail), at the host's rate; only when it says more than the filter's Length: delays in the filter, a Latency, or another rate |
    | Theoretical peak | The loudest output any full-scale input could make through the filter, rounded up to a tenth of a decibel (`up to +6.1 dB` for a filter that doubles the input), and whether the current Gain and Mix keep it within full scale, up to float rounding (`won't clip input up to full scale at this Gain and Mix`). If you need to turn Manual Gain down, the window gives a safe value you can enter, rounded down to a tenth of a decibel (`set Manual gain to −6.1 dB or lower`). If Manual cannot go low enough, it suggests Clip-safe (Static), or tells you to reduce the source filter’s gain if Clip-safe would play silence. For a long reverb, where that bound is far above what music makes, it says the bound is rarely reached and names Gain mode Auto (Estimated), with the gain it would play |

    A line that does not match (a filter for another rate, say) is marked with
    a warning sign and says what differs, in orange: `44100 Hz ⚠ the filter is
    for 48000 Hz`.
  - **Technical details**, folded away under a disclosure triangle:
    - **Files:** the filter's source (**Filter source**: its file's path,
      or the project or preset, with the request number the log gives it), a
      refused file's or preset's (**Refused file**, **Refused preset**), the
      whole explanation of a refused load (**Failed load details**), and, for
      a configuration list, the entry that plays, by its file name and, when
      another entry's file has the same name, the folders that tell them apart
      (`stereo/filter.cfg`), its place in the list and how many entries the
      list keeps (**List entry**;
      [configuration lists](plugin-filters.md#configuration-lists)).
    - **Output routing:** a line for each output with what reaches it through
      the filter, such as `Out 3: (In 1 + In 2) ×0.5, output delayed 48
      frames (1.0 ms)`; several paths into one output are joined by `;`. An
      output that no path feeds says `nothing: silent, in bypass too`. A filter that is not
      playing (kept for another rate or channels, or one the host could not
      start) has each line marked `(not playing)`, and every output is then
      silent, in bypass too.
      Very long mixes show a count with `details omitted` when listing them
      would print more than 256 input terms on one output. Repeated inputs
      count each time. The output delay still shows. In the Routing row,
      either side of a path with more than 256 routes shows its route count.
    - **Host and software:** the largest block the host sends at a time
      (`Host block size: up to 512 frames (10.7 ms); the host's own, not
      delay Convolver adds`), the software (version, FFT library, CPU
      kernels, the plug-in SDK, and what reads the sound files), and where
      the log is.
    - **Processing time:** whether the computer keeps up, as short
      labelled figures: how many blocks and how much audio they cover, the
      **Average block** and its share of the audio's time, the **Longest
      block** and its share of the time of the largest block the host said
      it would send, and how many blocks took longer than that. When the
      longest took more than half of it, a **Suggestion** line proposes a
      larger [Latency](plugin-settings.md#latency-and-tail), which uses less
      processor time per block. **About these figures** says what they
      cannot see: they measure only Convolver's own processing, by the clock,
      so they include any time the system took the processor away, and the
      host, other plug-ins and the audio device can still cause dropouts;
      and many hosts send smaller blocks than the largest they name, so a
      block can be late for the audio device while its share here stays
      below 100%. The figures start afresh when Speakers' levels do.
      An offline render (a host's export or bounce faster than real time) is
      not measured, and an **Offline render** line says so. The figures
      change at most every 2 seconds, and not while you have text selected
      in the details.

    On the same row:
    - **Copy Diagnostics** puts all of this, with the settings, each
      output's peak, samples over full scale and level when copied, the
      processing time, and this
      instance's recent lines from the Convolver log, on the clipboard as plain
      text, ready to paste into a report. Wait for **Copied** beside the
      button (VoiceOver and Narrator announce it too). If **Copy failed**
      appears, try again. If Convolver cannot read the log, the
      report says so and still includes the current settings.
    - **Show Log in Finder** selects the log file in the Finder (in a sandboxed host, the
      copy inside the host's container).

- **The settings**, always at the bottom, under a line:
  - **Gain** and **Mix**: a slider, the value in a box beside it and its unit.
    Most of the Gain slider's travel is between −30 and +12 dB, where gains
    are set, with the rest of its range (down to −100 dB and up to +24 dB)
    at its ends; the setting itself, and what the host and its automation
    see, stays in decibels. Type a value in the box and press Return (or
    move to another control) to set it exactly. Press Escape while typing
    to discard the edit and see the current setting again. On a Mac,
    1.4.71 and earlier could leave the edit pending. A value beyond
    the range stops at its end. Option-click a slider to put it back to its default
    (0 dB, 100% wet, and 100% for Width), as in Logic. Each slider and box says what it does
    when you hold the pointer over it.
    The Gain row starts with the **Gain mode** menu (Manual, Auto (Estimated)
    or Clip-safe (Static), [settings](plugin-settings.md#settings)). With Manual, the slider and box are Gain.
    With Estimated or Clip-safe, the slider dims and the box shows the
    calculated gain at full contrast. You can read the value but cannot edit
    it. You may briefly see **…** while the new mode takes effect. Choose
    Manual to set Gain yourself, starting from the gain that was playing
    ([choosing Manual](plugin-settings.md#choosing-manual-in-the-window)).
    A note under the row says what the box cannot: the Manual gain you had
    before; in Manual, what [Match loudness](plugin-settings.md#match-loudness)
    adds before Gain; that Convolver chose Auto because the file would play
    [far too loud](plugin-settings.md#a-file-that-would-play-far-too-loud); that
    each filter gets its own gain when it loads, while none is loaded; that the
    mode cannot work out a gain from the filter's IR values, so there is no
    filtered sound (the problems area says why and what to do while the filter
    plays); or, in Clip-safe for a filter such as a long reverb
    whose worst case is far above what music makes through it, that it plays
    far quieter than music needs, naming Auto (Estimated) and its gain.
    Moving or resetting a slider drops a value you had not finished typing
    in its own box. On macOS, a host or preset change preserves a value you
    are still typing. After you press Return, the box follows host and preset
    changes even while it has keyboard focus.
    Leaving a box without changing it sets nothing, so the rounded value it
    shows does not replace a more exact one, or one the host has set since.
    Mix is labelled Dry and Wet at its ends. When there is no dry signal
    (with most crossovers, say: see [bypass](plugin-settings.md#bypass)) Mix has no effect, so its
    label and slider are dimmed and a note under them says why. Each note
    has room kept for it, so one coming or going moves nothing. A host that shows
    Convolver's window shows it instead of its generic controls, so the
    settings are here. Moving a slider changes the setting and tells the
    host, and the sliders follow changes the host makes (automation, its own
    controls), except the one you are dragging. A drag is one change for
    the host's automation, and for its undo where the host has one for plug-in
    settings ([GarageBand](plugin-hosts.md#garageband) has not), from mouse down to mouse up, and every
    other change (a typed value, a menu choice, Option-click) is one change
    of its own: the Audio Unit sends the parameter's begin and end gestures,
    as the VST3 window sends its edits.
  - **Latency**, a small grey line under Mix, since most people never need
    it: a menu of delays in frames, from `0 frames` up, with the delay
    a choice adds at the host's rate beside it ("Adds 21.3 ms", or "No added
    delay" at zero). A new choice plays at once; if it cannot (the computer is out of memory, say), the old
    one keeps playing, the row says "pending: the previous latency still
    plays" (the problems area does not repeat it) and the Convolver log says why
    ([settings](plugin-settings.md#settings)). While the host has the plug-in stopped, the row
    says the choice "applies when the host next starts the plug-in". The host is told the
    delay, so it can delay
    other tracks to keep them in time. **Report filter's delay**, a tick box at
    the end of the row, adds the filter's own delay to that ("Reports 85.3 ms:
    the filter's own delay"); where the filter has none that a host can make up
    for, a line over the row says why
    ([settings](plugin-settings.md#report-filter-delay)).
The text in the problems area and Details can be selected and copied; for the
speakers' levels and settings, use Copy Diagnostics. The controls are standard macOS ones
with names for VoiceOver, and they follow the system's light or dark appearance. The
window updates twice a second while it is on screen. While the host restores
a project or preset on another thread, it shows what plays until the
filter is ready.

### Two filters in Response

While you [compare two filters](compare-two-filters.md), every view shows both,
so you can see what you are listening for:

| View | What is added |
| --- | --- |
| **Frequency** | The other filter's curve, dashed, and a strip under the plot with the difference between the two at the selected speaker. The strip reaches 6 dB either way, or 12 or 24 dB when it needs to. **Show Difference** in **Plot options** gives its room to the plot |
| **Impulse**, **Phase**, **Decay** | The other filter's curve, dashed. With **Show Bands**, the bands are those of the filter that plays, beside the other's whole decay |
| **Routing** | `≠` in each cell where the two differ, by their impulse response, gain or delay; the lines under the table say how |

- Each speaker keeps its colour, and names at the ends of the curves say which
  filter is which: `Left, Now` and `Left, Before`, or `Left, A` and `Left, B`.
  The curves of speakers that are not selected are faint, and only the filter
  that plays is named there.
- Both are drawn as you would hear them: at their own gains, with what **Match
  levels** and **Match timing** do to each. With **Plot shows: Filter only**, both
  are drawn as designed.
- The finding says how the two differ: in level, in when they arrive, in group
  delay, or in how long they take to fade. **More about this difference** gives
  each filter's own figures, the other views' differences and the other
  speakers'.
- The difference is always the same way round, whichever plays: Now less Before,
  the filter less **No filter** or the one you marked as the uncorrected
  reference, and otherwise A less B. Levels more than 40 dB below the highest
  are left out, because neither filter is heard there.
- The cursor's line and **Copy Data** give both filters and the difference.

The other filter is analysed after the one that plays, so its curve can come a
moment later. A switch then draws at once.

## In VST3

On macOS and Windows, the VST3 plug-in's window behaves as
above, except:

- Details' first line names the instance as the log does (`VST3 #2`).
- An accepted file is reported to the host as a change to the project;
  hosts differ in what they do with it (see above).
- The **Bypass** checkbox at the end of the top line edits Convolver's
  bypass parameter. The plug-in sends the edit to the host for automation
  and undo. The host may have a separate bypass switch. In
  [VSTHost](plugin-hosts.md#vsthost), that switch can stay clear while
  Convolver passes the dry input. Audio Unit hosts provide their own
  bypass button. Don't use either with a filter that protects a speaker
  driver ([crossovers, Bypass and Mix](crossovers-and-bypass.md)).
- The filter's name after reopening comes from the small record of the
  file's name that VST3 keeps with the project and its presets (see the
  top line, above), whether or
  not the window was open, and is shown only while the filter saved with it
  plays: a preset or an undo that brings another filter shows "Saved filter
  (no name)", unless it holds a preset's own name, which it shows instead. A
  refused preset leaves the playing filter's name, on screen and in the
  saved project, although the host sends that preset's record too. A
  preset made by `convolver-preset` holds such a record too, naming the
  file it was made from.
- **Bypassed** can appear before the next audio block. If the sound seems
  unchanged, [copy diagnostics](report-a-problem.md#2-collect-convolvers-messages)
  while playing to compare the window with the last audio processed.
- The plug-in never asks the host to resize its window once it is open:
  showing the technical details scrolls Details instead.
- The software line names macOS AudioToolbox as the reader of sound files,
  as in the Audio Unit.

## On Windows

The VST3 window on Windows is built from
Windows' own controls, with the same parts in the same order, and behaves
as the VST3 window above, except:

- Gain, Mix and Width are trackbars: drag one, or use the arrow keys (1% of the
  travel a step: 1% wet for Mix, 2% for Width) and Page Up and Page Down (10%). A drag
  is one change for the host's undo; each key press is one change.
  Ctrl-click a trackbar to put it back to its default (0 dB, 100% wet, Width 100%), as
  Option-click does on macOS. The mouse wheel changes Gain, Mix, Width, Gain mode
  or Latency only once you have clicked it or reached it with Tab;
  otherwise it scrolls the window, so scrolling past them changes
  nothing.
- Choose Filter is a split button: its main part is Choose File…, and its
  arrow opens the menu. The file dialog is Windows' own, and the host's
  window waits while it is open.
- The problems area's symbol is Windows' own error, warning or
  information icon, in a box of the same red, orange or blue.
- The **Show** bar's choices are four buttons side by side, one pressed.
- The status is a dot and a word. The dot is filled where macOS draws a
  filled symbol (Active in green, Load failed in red, Audio fault, Silent
  and Active with a problem of its own in orange) and a ring otherwise: orange for Mismatch, a kept filter that does not suit
  the host, and grey for the other statuses. The
  green, red and orange are dark shades, each above 4.5:1 against the
  window. The word is in
  the ordinary text colour, as on macOS, and always says it.
  Text in the problems area and the technical details
  can be selected and copied; other labels cannot.
- Where Convolver asks before a change (**Reset Alignment…**, or unticking
  **Never play unfiltered sound**) or which of two files is the left side,
  Return cancels; on macOS Return does nothing. Escape cancels on both.
- A dimmed item of the Choose Filter menu says why in the item itself, as
  Windows' menus show no tooltips.
- The technical details fold away under a **Show technical details**
  checkbox. Scroll down to read a long report.
- Tab and Shift+Tab move between the window's controls, unless the host
  takes those keys for itself first. Space chooses the workspace, speaker or
  scale that Tab reached.
- The window gives screen readers control names and slider values through
  UI Automation: the Gain slider reads its setting, such as "−12 dB", and
  Mix its share of wet sound, such as "100% wet", and a file that fails to
  load is announced once as it appears, though Narrator can miss that just
  after a menu closes. With Convolver 1.4.53, in
  [REAPER on Windows](../project/host-compatibility.md#windows-hosts),
  Narrator reported Gain as a percentage of the slider's travel (48% at
  −12 dB) and skipped the warning; there, Tab to the Gain box to read the
  value in dB, and move to the message to read the reason. NVDA still
  needs checking.
- The window follows the screen's scaling and uses only the
  system's colours in high-contrast mode; it stays light in a dark host,
  since Windows' standard controls have no dark style.
- **Show Log in Explorer** selects the log in File Explorer. The software line names
  libsndfile as the reader of sound files: WAV, RF64, W64, AIFF, CAF and
  headerless files named in a `.cfg`; the packages' reader does not
  read FLAC.

## On Linux

The VST3 plug-in's window on Linux is a smaller one: the top line, the
filter's description, any problem, up to eight filters to compare, the settings
and what is set for each speaker, in words. It has no **Show** bar, so it lacks Response,
Details and the controls of Speakers, and also Recent Filters, Reload,
Previous and Next, Try an Example and Copy Diagnostics. It loads one file at a
time: a left and a right file, or a folder of sample rates, need a `.cfg` or a
[configuration list](configuration.md#paths-and-configuration-lists). The
[Convolver log](plugin-status.md#the-convolver-log) has what Details
shows, and [`convolver --inspect FILTER --response`](command-line-checks.md#what-a-filter-does)
says what a filter does. The LV2 plug-in has no window.

<img src="images/window-linux.png" alt="Convolver's Qt 6 window on Linux playing echo.txt: on the top line Choose Filter, the arrow for its menu, the list's name, Active with a green tick, and Bypass; under it 2 in to 2 out, 48000 Hz, 1 of 4 rates, 900.0 ms long; then Gain 0 dB, Gain mode Manual with Match loudness unticked, Mix 100% wet, Width 100% between Mono and Wide, Latency 0 frames with no added delay and Report filter's delay unticked; Speakers says No speaker is adjusted; at the bottom Never play unfiltered sound, unticked, and Reset All Alignment, dimmed" width="560">

The picture shows version 1.7's window with Qt 6, in REAPER. The GTK 4 one
has the same controls.

- **What it needs.** Qt 6 (6.2 or later) or GTK 4 (4.6 or later) on the
  computer ([install](install.md#linux) names the packages). A small
  program inside the plug-in's bundle draws the window with the desktop's
  own copy; Convolver's package holds neither. The plug-in starts the
  Qt 6 program, and the GTK 4 one where Qt cannot run. A Wayland session
  shows the window through XWayland.
- **Without it.** With neither Qt 6 nor GTK 4, or where the window cannot
  be shown for another reason, the plug-in loads, plays and saves as it
  does with the window. The first plug-in window you open then holds a
  note in place of the controls, which says that the window cannot be
  shown, that it needs Qt 6 or GTK 4 and that the Convolver log says what
  failed. From then on
  the host shows its own controls
  ([on Linux](first-sound-in-a-host.md#on-linux)). After installing Qt 6
  or GTK 4, restart the host: the plug-in does not try again until then.
  Where no display is named at all (`DISPLAY` is not set, as for a
  render on a machine with no screen), the plug-in offers the host no
  window and the Convolver log says so; a project saved with the window
  open loads and plays there.
- **The top line** has **Choose Filter…**, the filter's name (shortened
  in the middle where it does not fit, and whole in its tooltip), the
  status and **Bypass**. The status is a symbol and a word, as on macOS:
  a green tick for Active, a red cross for Load failed, a warning sign for
  Silent, an Audio fault and Active with a problem of its own, a clock for Waiting for host and Mismatch, a
  pause sign for Bypassed and a broken ring for No filter. A symbol is
  orange where something needs attention. The colours suit a light or a
  dark desktop, and the word is in the ordinary text colour. Under the top
  line are the filter's description
  (`2 in → 2 out · 48000 Hz · 1.37 s long`) and, when there is a
  problem, its headline in bold with what still plays, the reason and the
  fix, as in the problems area above. A long explanation scrolls, and the
  text can be selected and copied.
- **Choose Filter…** opens the desktop's file dialog for one file: a
  `.cfg` configuration, a configuration list, an IR file or a Convolver
  `.vstpreset` ([loading a filter](plugin-filters.md#loading-a-filter)).
  Cancel changes nothing. A dialog still open when the host hides the
  window or restores a project closes, and nothing is loaded. A desktop's
  own dialog that cannot be closed for it stays, and a file then chosen
  in it is not loaded.
- **The arrow beside Choose Filter…** opens the **Choose Filter** menu, with
  **Compare With Another Filter…** for a second filter and **Add Filter to
  Compare…** for more. **Compare With** followed by a letter and name
  [changes the pair](compare-two-filters.md#compare-more-than-two).
  Each of the two rows under the top line shows a **Play** button, or
  **✓ Playing** for the one you hear, and what was done to its level and
  timing. **Match levels** and **Match timing** are above them. **Rename**
  asks for the name in the window, where the message is: Return enters it
  and Escape leaves it.
- **Gain, Gain mode, Mix, Width and Latency** follow in that order, with the
  notes the other windows show ([settings](plugin-settings.md)). Drag a
  slider or use the arrow keys; Ctrl-click puts it back to its default
  (0 dB, 100% wet, Width 100%). In a box, Return or leaving the box enters the
  number, and Escape drops what you typed; text that is not a number is
  refused with the desktop's bell. Gain takes no changes while a Gain
  mode other than Manual sets it. Choosing **Manual** takes over the
  gain that was playing, and a file that would play far too loud is
  played in Auto (Estimated), as in the other windows
  ([Gain mode](plugin-settings.md#choosing-manual-in-the-window)); the
  note under Gain mode says which, and a Manual that is refused rings
  the bell too. Where Mix or Width does nothing to the filter, its row is
  dimmed and the reason stands in place of the words under its slider.
- **Match loudness** is beside Gain mode, with what it does to the filter in a
  few words ("takes off 27.9 dB first") and the whole of it in its tooltip.
  **Report filter's delay** is beside Latency, with the reason under the row when
  there is no delay to report. Both do what they do in the
  [other windows](#what-the-window-shows).
- **Speakers** (named **Outputs** while no output has a name) says what a
  project or preset does with each one, such as
  `Out 3, Left treble: −3.0 dB, 0.46 ms (22 samples), inverted; Out 4: muted`,
  or `No speaker is adjusted.` When they do not all fit it ends with
  "and 3 more"; its tooltip has the whole list. The settings themselves are
  [changed on macOS or Windows](line-up-speakers.md). Under it are:
  - **Never play unfiltered sound**, for a driver connected directly to its
    amplifier ([when to tick it](crossovers-and-bypass.md#never-play-unfiltered-sound)).
    Unticking it asks first.
  - **Reset All Alignment…**, which clears every speaker's mute, trim, delay
    and polarity. It asks first, and says which speakers it unmutes and what
    it removes.
- **A question or a notice** appears under the top line, with its buttons
  beside it, and not in a window of its own; a long one scrolls. The keyboard
  goes to a question's **Cancel**; Escape is Cancel too. Choosing a filter in
  the window or restoring the project withdraws the question. When a preset
  lifts a mute or unticks the box, a notice says so until you press **OK**.
- **Keyboard and screen readers.** Tab and Shift+Tab reach every control,
  unless the host takes those keys for itself first. When the file dialog
  closes, the window takes the keyboard back about a tenth of a second
  later (a little longer after the desktop's own dialog), once the desktop
  has given it to the host: a key pressed in that moment goes to the host.
  Each control has a name for a screen reader. When a load you asked for in the window
  finishes, Orca says the result once: "Loaded room.cfg.", or the problem
  as the window shows it ("Problem:" and what was refused, then what still
  plays, why, the fix and the cause; of a very long problem, the lines
  that fit whole). It also says which filter plays after a switch, and why
  something you did to two filters changed nothing. That needs Orca 44 or later, and in the GTK 4 program
  GTK 4.14 or later.
- **Size.** The window opens 560 by 620 at a desktop scale of 100%, and
  then takes the size the host gives it. Nothing it shows makes it grow
  or shrink. Where a host gives it less room than its controls need, the
  Qt 6 program draws them closer together, and the GTK 4 program keeps
  their size and shows what fits of them.
- **If the window closes by itself,** close the plug-in's window in the
  host and open it again: the window program is started again only then.
  The sound and the host's own controls go on without it, and the
  Convolver log says what happened.

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
