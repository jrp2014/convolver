<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Plug-in status and the Convolver log

[Using Convolver](README.md) · [How the plug-ins behave](plugins.md)

Read **Status** in your host (VST® 3 or Audio Unit) or in
[Convolver's window](plugin-window.md).

| Status | What to check |
| --- | --- |
| Active | The filter is running. If you hear nothing, [check the track routing](troubleshooting.md#a-plug-in-plays-silence). |
| Mismatch | Convolver has kept the filter. Match the project sample rate and track channels to it. |
| Load failed | Check which file failed. A previous filter may still be playing. |
| Silent | Check the filter's IR files and the Gain mode. |

If the sound differs from what the window shows, look for `Started at` in
the [log](#the-convolver-log). It shows the sample rate used for playback.
LV2 writes to the host's log.

## The Status parameter

The Status parameter is a read-only parameter that hosts can list with the
plug-in's controls, for example in their generic plug-in window or parameter
list. It never changes the sound, is never automated, and is not restored
from saved projects. Where the host shows parameter text, it reads, for
example (some hosts show only the status name in the first column):

| Status | Example text |
| --- | --- |
| Active | `Filter loaded: 48000 Hz, 2 in, 2 out.` |
| Silent (a filter that suits the host but plays no sound) | `Filter loaded: 48000 Hz, 2 in, 6 out. The filter plays as silence; see the Convolver log.` (or `… Silent: the Gain mode has no gain for this filter.` when the Gain mode cannot work out a gain for it) |
| No filter | `No filter: audio passes unchanged. Choose a filter or load a Convolver preset.` (where no window can be shown, on Linux: `… Load a Convolver preset.`) |
| Load failed (silence) | `Silent: the plug-in could not start the filter. Details in the Convolver log.` (or, for a damaged first preset or file, what is wrong with it) |
| Load failed (previous filter kept) | `Load failed, previous filter kept: the filter has 2 in, 6 out, the host 2 in, 2 out. Details in the Convolver log.` |
| Waiting for host | `Filter loaded: 44100 Hz, 2 in, 2 out; waiting for audio settings from the host.` (for a file chosen in the window: `Filter selected. Waiting for the host's audio settings.`, see [when a chosen file is checked](plugin-filters.md#loading-a-filter); for a configuration list: `Configuration list loaded (3 entries); waiting for audio settings from the host to choose one.`) |
| Mismatch (a kept filter that does not suit the host) | `Silent, waiting for 44100 Hz: the host runs at 48000 Hz. Details in the Convolver log.` (`Silent, waiting for 2 in, 6 out: the host has 2 in, 2 out. …` for the channels; `Silent, bypass too, waiting for …` while bypassed) |
| Audio fault | `Audio fault: output too large, silenced and the filter restarted. Details in the Convolver log.` |
| Bypassed | `Bypassed: the input plays unfiltered.` (`Bypassed: silent, as the filter's inputs and outputs differ.` for a filter with different input and output counts, such as a crossover, `Bypassed: silent, as not every output is fed by its own input.` for one with equal counts that leaves some output without its own input, such as a stereo two-way crossover with 4 inputs and 4 outputs, and `Bypassed: silent, as you chose never to play unfiltered sound.` with [that box](crossovers-and-bypass.md#never-play-unfiltered-sound) ticked) |

If a host's own parameter list ever shows an older Status than
Convolver's window or its log, trust the window and
the log.

**Active** means a filter is loaded and the host has started the plug-in at
a rate and channel layout the filter suits. It does not follow the host's
transport: a paused or stopped project still reads Active, as the filter is
ready to play the moment audio arrives. **Silent** replaces Active when
the filter suits the host but nothing is heard: every value in its IR
files is zero or too small to play, or the Gain mode cannot work out a
gain for it and Mix lets no dry signal through (Mix at 100%, or a filter
[without a dry signal](plugin-settings.md#bypass)). Where Mix still lets the
dry signal through, the status stays Active and the text says `The Gain mode
has no gain for this filter: only the dry signal plays.` The window says “Only the dry signal
plays.” Silent clears when a filter that sounds loads, or when the
Gain mode or Mix lets sound through. LV2 hosts show it as running, as
they do Active. **Bypassed** shows while the host's
bypass (or, in VST3, the window's Bypass checkbox) is on and a filter is
loaded; a problem (Load failed, Audio fault) still shows first. A host that
switches the effect off altogether, rather than bypassing it, may route the
audio around Convolver and stop calling it, so the status can stay as it
was; what you hear then is the host's doing.

The text also follows the [settings](plugin-settings.md#settings) when no filter
is heard. With no filter loaded and Gain or Mix changed, it reads, for
example, `No filter: audio passes at -20.0 dB (Gain and Mix).` A kept
filter that does not fit plays silence whatever Mix is, so it reads
`Silent, waiting for ...` at any Mix. While bypassed it still shows a
failure, or what a kept filter waits for, but says what bypass plays, the
input unchanged where there is a dry signal: a kept filter that does not
fit reads `Silent, bypass too, waiting for 44100 Hz: the host runs at 48000
Hz.`, and with no filter loaded it reads `No filter. Bypass is on: audio
passes unchanged.` whatever Gain and Mix are. Where bypass plays silence,
after a failed load with no filter kept, with a kept filter that does not
fit, with a filter [without a dry signal](plugin-settings.md#bypass), or when
the host's inputs and outputs differ, it still says so. The
window's report and the Convolver log say what bypass plays. If the plug-in
could not start the selected filter and then refuses another, the selected
filter stays silent even with bypass on. A
filter at Mix
0% adds `Mix 0%: only the dry signal plays.`

**Audio fault** means something went wrong in the audio while it played, with or
without a filter loaded: the output became too large to represent (an extreme
input level or filter gain), the host sent invalid samples (not a number or
infinite, usually from a plug-in before Convolver), or the host passed
buffers that do not match its setup, such as more frames than its largest
block or other channels. Convolver silences invalid samples and output too
large to represent rather than pass them on. It refuses a call that does
not match the setup, with an error, and writes no output for it, so the host
may play whatever its buffers already held, such as the unfiltered input.
The log says what happened, how often and what to change. The status stays at
Audio fault until a filter loads or the host restarts the plug-in (stops
and starts it, for example by changing the sample rate). A load that fails
shows Load failed instead, as the more urgent message, and faults from before
a filter loaded do not come back once it plays; the log still records them. Some hosts show Audio fault
while playing but fill in the log line and the text only when the project is
saved or the host restarts the plug-in.

**Waiting for host** means a filter is loaded but the host has not sent its
audio settings (sample rate and channels) yet, usually because it has not
started the plug-in; pressing Play is not needed. Once it sends them, the
status becomes Active if the filter fits.

**Mismatch** means the host has sent its settings and the filter does not
suit them: the filter is kept, and Status says what it waits for (`Silent,
waiting for 44100 Hz: the host runs at 48000 Hz.`) until the host starts the
plug-in with settings that suit it; a configuration list names every rate
or channel count its entries play at (`Silent, waiting for 44100 or 96000
Hz: the host runs at 48000 Hz.`). It is orange, not red, as nothing was
refused (the window's [status](plugin-window.md)). Load failed always means
a request was refused or a filter could not start. Some hosts show a
separate copy of the plug-in in its window, not the one that plays.
Audacity's real-time effects window is one: its copy usually reads Waiting
for host, but Audacity may start it briefly at 44100 Hz, whatever the
project's rate, and then it can read Mismatch (`Silent, waiting for 48000
Hz: the host runs at 44100 Hz`) while the playing copy is fine. When the window and the sound disagree, trust the log: each copy has its
own number (`VST3 #1`, `VST3 #2`), and the one playing logs `Started at` with
the rate the host plays at.

**Settings that do not play as chosen.** Status also says, after its own
words, when a setting you chose does not play as chosen: `Latency 1024
frames not in use yet.` when the Latency you chose has not been applied (the
log says why, if it could not be), and `Silent: the Gain mode has no gain
for this filter.` when the Gain mode cannot work out a gain for the filter
at all (`The Gain mode has no gain for this filter: only the dry signal
plays.` when Mix lets the dry signal through). A load failure, a fault or a kept filter's wait
comes first, and the window's report gives the details. With Gain mode at
Estimated or Clip-safe, Status also gives the gain that mode plays
(`Filter loaded: 48000 Hz, 2 in, 2 out. Estimated gain -7.3 dB.`), for
hosts that show only their own controls, where Gain's value is not what
plays. Status holds at most 127 characters: when there is more to say, the
Latency note goes first, then the pointer to the log, then the gain that
mode plays, so that a warning such as `The filter plays as silence` stays
whole. LV2's `status` port has six values (see
[LV2 ports](plugin-lv2.md#lv2-ports)): Bypassed reads as Active, and while a new Latency
is applied the filter plays on and the port stays at Active; the host's log says what is happening.

**What Status leaves out.** In the VST3 and the Audio Unit nothing says that
a filter is still loading: the earlier status shows until it is done, as
these formats load on the host's own thread. Some things no plug-in
can see: a host that stops calling Convolver instead of bypassing it (see
Active above), a separate copy the host makes for export or playback (see
Mismatch above), and whether the host applied the latency Convolver
reports. If a track sounds late after a Latency change, stop and start
playback, and check that the host's delay compensation is on.

**The rate a host plays at can differ from the rate it exports at.** A
filter for another rate than playback's is refused during playback even
when an export at the filter's rate works. Audacity 4 plays real-time
effects at the rate in *Audio setup › Audio settings › Default sample rate*
(44100 Hz unless changed). Check the playing copy's `Started at` line in
the log for the rate it runs at (in Audacity the window's Host audio settings line
can belong to a copy that does not play), and set the host's playback rate
to the filter's. Every refusal for the rate ends its Fix with "The host may
play at a different rate from the one it exports at.", wherever the Fix is
shown: the window, Status details and the Convolver log, or LV2's host log.

## The Convolver log

Find the instance that logged `Started at` for your playback rate.
Read the `Request` lines for that instance to see which filter loaded
or why it failed.
[Report a problem](report-a-problem.md#2-collect-convolvers-messages)
gives the commands to copy the log.

### macOS

Open `~/Library/Logs/Convolver/Convolver.log` or look under Log Reports in
Console. GarageBand can keep the file inside its own container
(`~/Library/Containers/<host>/Data/Library/Logs/Convolver/`).
The same messages go to the system log.

### Windows

Paste `%LOCALAPPDATA%\Convolver\Convolver.log` into File Explorer.
[Convolver Doctor](report-a-problem.md#convolver-doctor) also lists recent sessions.

### Linux

For VST3 open `~/.local/state/convolver/convolver.log`, or
`$XDG_STATE_HOME/convolver/convolver.log` if set. For LV2 check the host's log.

### Read a request

The Convolver log is a text file with one line for each filter loaded,
each time the host sends its audio settings (the sample rate, channels and block
size), and each failure, explained in full with what to change. Each line
starts with the time, the Convolver version, the format and instance (`VST3 #2`),
the host program and its process number. Loads and refusals are numbered
(`Request 3:`), so you can follow a sequence of presets. In VST3 and the
Audio Unit the line for an accepted filter ends with how long Convolver took
to prepare it, and on what: `Preparing it took 41.3 ms (checks 0.3 ms, gain
figures 15.0 ms, building the playback 26.0 ms).` So does the LV2 line for a
saved filter a session keeps although it cannot play it. Reading the file
comes before that and is not counted.

**When a load fails**, check what is playing first. Read `Fix:` for what
to change and `Cause:` for the details. This example occupies one line
in the file, wrapped here for readability.

```text
Request 2: Not loaded; the previous filter keeps playing:
/Users/me/Music/Convolver/echo-44100-stereo/filter.cfg cannot be used
with this host: its sample rate is 44100 Hz, not 48000 Hz.
Cause: /Users/me/Music/Convolver/echo-44100-stereo/filter.cfg is a
configuration for 44100 Hz audio with 2 input channels and 2 output
channels (the first three numbers on its first non-comment line).
Fix: Use a filter made for 48000 Hz (with IRs recorded or designed at
that rate), or set the host's project or audio device to 44100 Hz. The
host may play at a different rate from the one it exports at.
Note: Convolver never resamples, so a filter only fits audio at the rate
it was made for. A configuration list can hold one configuration per
sample rate and picks the matching one automatically.
```

The VST3 plug-in
also logs host settings it cannot use, with the reason: a sample rate outside
1 to 768000 Hz, a block size or sample type it does not take, or a change of
channel layout while it plays. A channel layout it cannot take (no channels,
more than 16, or more than one bus) is logged once for each instance as an
offer it declined, not as a problem: hosts often offer several, and REAPER
offers every instance 64 channels each way first. The `Started at` line
after it gives the layout in use. Every format logs, with how often, audio
the host sent while Convolver was not running (as a problem): none of it
played the filter, and Status does not change, since nothing was running
to show it. The VST3 plug-in also logs audio calls that gave it no input
or nowhere to write its output (as notes), which play no filter there and
leave Status unchanged. The first of each kind is logged at the next save,
start or stop, or within ten seconds while the VST3 or Audio Unit window
is open; later
ones at most every five minutes, and at each start and stop. A call the
host makes that Convolver must refuse while it runs, because it does not
match what the host set up (more frames than the largest block, other
channels, or, in the Audio Unit, an input that is not connected or could
not be fetched, or an output bus it does not have), shows Audio fault, and the log says what the last one
held. A save that fails is logged in every format,
since some hosts do not say so: the project or preset saved then does not
hold the filter. The first line each
time a host starts Convolver says what is running: the version and whether
it is the 32-bit or 64-bit build, the FFT
library, the processor instructions it uses, the plug-in SDK it was built with (VST3 and Audio Unit), the process, and the plug-in file the host
loaded, which shows which installed copy it chose (or, when the system
does not name it, says so). When something does not work, send
this file with your [report](report-a-problem.md).

If the file cannot be written (its folder cannot be created or written to, or
there is no home folder), the Status text ends with "The log could not be
written." instead of pointing to it, and the lines go to the
host's standard error output instead (and, on Windows, to the debugger output,
which DebugView shows).

When the file passes 1 MB it is renamed with `.old` added and a new one is
started. Setting the environment variable `CONVOLVER_LOG` to a file path
sends the log there instead, and the window's
[Recent Filters](plugin-window.md#what-the-window-shows) list beside it; on macOS and Linux, setting it empty turns the file off (the Status text
still points to the log; on macOS the lines are in the system log) and
keeps no Recent Filters list. LV2 has
no file of its own: it writes to the host's log, including why it refused to
start at the host's sample rate and when a save failed. Each line names the
instance it comes from, as `Convolver LV2 #2:`, numbered as the instances
start, so the lines of two instances can be told apart; a refusal to start
says only `Convolver:`, as no instance started.

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
