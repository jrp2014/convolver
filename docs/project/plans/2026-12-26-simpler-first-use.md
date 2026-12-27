<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Simpler first use

For jrp, who decides how Convolver's window meets someone new, and for
whoever then builds it (TODO
[PLUG-119](../../../TODO.md#editor-stabilisation-of-23-december-2026)). It
says what changes in the macOS and Windows windows, what each choice costs,
and how the result is tested. It changes no code.

**In short:** the empty window offers a file or an example at once.
Response shows the plot, its main controls and one finding, and the plot
gets the room that saves. Choosing Manual keeps the level you were hearing.
A reverb far too loud for the defaults is not played at full force.
Latency takes less notice than Gain and Mix.

jrp decided the open questions on 26 December 2026
([his decisions](#jrps-decisions)).

Contents: [where things stand](#where-things-stand) ·
[the empty window](#the-empty-window) ·
[Response's first view](#responses-first-view) ·
[choosing Manual](#choosing-manual) ·
[a filter too loud for the defaults](#a-filter-too-loud-for-the-defaults) ·
[Latency](#latency) · [problems](#problems) · [Linux](#linux) ·
[filter banks and outputs](#filter-banks-and-outputs) ·
[steps and tests](#steps-and-tests) · [jrp's decisions](#jrps-decisions)

## Where things stand

The window's design is Option E of the
[filter banks, outputs and display plan](2026-12-12-filter-banks-outputs-and-display.md#the-window),
with the stable frame of PLUG-110: the top line, the description, the
**Show:** bar, the problem, the workspace, then playback, none of which
moves under the pointer. This plan keeps that frame and changes what is
inside it.

What was found on `main` at 9661a1f (1.4.110), 26 December 2026:

- **With no filter** the box says "Audio passes unchanged." and offers
  **Choose File…** alone. The examples are named in a note and reached
  through the **Choose Filter** menu, and nothing visible says a file can
  be dropped, although the pictures agreed on
  [19 December](../../archive/test-results/2026-12-19-option-e-design/README.md)
  show both.
- **At 560 × 640** Response stacks up to nine rows, and the plot takes
  what they leave.
- **Choosing Manual** goes back to the Gain set before, 0 dB in a new
  instance, whatever Auto (Estimated) or Clip-safe (Static) was playing.
- **At the defaults** a filter with a full-scale peak plays as it is,
  which for a long reverb is far above its input
  ([measured below](#a-filter-too-loud-for-the-defaults)).

Out of scope: the workspaces' order and names, the plot's calculations,
the settings' identities, ranges and defaults in a host, and the saved
state. Nothing here changes any of them.

## The empty window

As agreed in the
[Option E design](2026-12-12-filter-banks-outputs-and-display.md#exceptions):

- The box leads with **Choose a filter to start.** Its two buttons are
  **Choose File…** and **Try an Example ▾**, side by side. The second opens
  the same nine examples as the **Choose Filter** menu, which keeps them.
- Under them: "You can also drop a filter's file on this window. Try an
  Example plays one at once, such as a concert hall reverb."
- It still says that audio passes unchanged, or that nothing plays where
  the input cannot be passed on.
- The plot's place says "The filter's response appears here once one is
  loaded."
- After a first load fails, the box keeps both buttons under the reason.
- Where the examples are not installed, **Try an Example** stays and names
  the folder it checked, as the macOS menu does now. Windows leaves the
  submenu out today, and changes to match.

Both buttons are in the Tab order, **Choose File…** first, and each has its
words as its accessible name.

![The empty window at 560 × 640, macOS in Light and Dark and Windows in Light: "Choose a filter to start." above Choose File… and Try an Example, and the plot's place saying what will appear](2026-12-26-simpler-first-use/empty-window.png)

## Response's first view

jrp's review of 24 December 2026 sorts the window into three levels:
**everyday** (the filter, its status, the plot, the main finding, Gain, Mix
and Latency), **analysis** (smoothing, cursor, routing, decay and
interpretation) and **diagnostics** (paths, host settings, processing
statistics and failure details). Response's first view is the everyday
level; the others stay one step away, where they are now.

From the top, the first view has (jrp, 26 December 2026):

1. **View**, **Input** where there is a choice, **Show Bands** in Decay,
   and **Plot options ▾** at the end of the same row.
2. The plot, with its legend, which still selects the speaker.
3. The main finding, with its "Try:" line. A reverb's is
   [one plain sentence](#a-reverbs-first-finding).
4. **More about this filter** and, in Decay, **Decay times by band**, side
   by side.

![A correction in Response at 560 × 640, just after Manual took over Clip-safe's gain: the note under Gain says "Taken from Clip-safe. Your earlier Manual gain was −6.0 dB."](2026-12-26-simpler-first-use/manual-after-clip-safe.png)

The pictures here are mock-ups of 26 December 2026, not the built window.

What moves:

| Now | Then |
| --- | --- |
| **Plot shows** on its own row | In **Plot options**, which says when the plot shows the filter only |
| The caption, always | Shown when Mix or Bypass makes what is heard differ from the plot, or the plot shows the filter only; always in **Copy Data** and the accessible description |
| The **Speaker** row and its level | In **Speakers**, which has every speaker's level |

A trial of these changes in the real Windows window (run under Wine at
100%, 560 × 640) gave the plot this height in pixels, its axis labels
included:

| Filter | Now | All three moved | Speaker row kept |
| --- | --- | --- | --- |
| Concert hall, Decay | 142 | 241 | 218 |
| Echo, Decay | 130 | 229 | 206 |
| A correction, Frequency | 150 | 241 | 218 |
| With a message above it | 110 | 174 | 151 |

The agreed picture of a single reverb on 19 December already had neither
**Plot shows** nor a **Speaker** row; both came with the build. The macOS
window has not been tried. Its rows are nearly the same, so a
similar gain is likely.

**Problems never go behind a disclosure.** A finding that warns, such as a
large bass boost, stays in the first view with the finding.

**The scroll cue.** The first view fits without scrolling. Once a
disclosure is open, or a problem leaves less room, the workspace scrolls.
The edge that has more beyond it then fades out, as in the design agreed on
[19 December](../../archive/test-results/2026-12-19-option-e-design/README.md),
and the scroll bar stays visible, as on macOS since PLUG-109. Opening a
disclosure scrolls its first lines into view. In high contrast a plain line
takes the fade's place.

### A reverb's first finding

For Convolver's Concert hall example the window now says: "the energy
decays 84 dB before the response ends at 2.11 s. T30 1.96 s; no EDT: the
curve falls 2.4 dB from one sample to the next, and EDT allows 1.0 dB." It
becomes one plain sentence, and these figures and reasons move whole to
**More about this filter** and **Copy Data**. The command line keeps its
wording.

| What the analysis gives | The sentence |
| --- | --- |
| T30 or T20, and the curve itself falls by 60 dB | "Fades by 60 dB in 1.9 s.", the time from the first arrival to where the plotted curve crosses −60 dB |
| T30 or T20, but the curve ends or meets its noise floor before 60 dB | "Estimated decay time 1.9 s."; **More about this filter** adds the part of the fade it was fitted to, −5 to −35 dB for T30 or −5 to −25 dB for T20 |
| Neither, because the fade is too short | "No reliable decay time: the filter ends before it has faded far enough." |
| Neither, because the level falls in steps | "No reliable decay time: the level falls in steps, as separate echoes do." |
| Neither, because the fade is not steady | "No reliable decay time: the fade is not steady." |
| Neither, because noise hides the fade too soon | "No reliable decay time: the fade meets the filter's noise before it has faded far enough." |
| Neither, because the end is too near | "No reliable decay time: noise or a cut-off near the end may shape the fade." |

The [three checks](../decisions.md#diagnostics) that decide whether a decay
time is given do not change, and no new threshold is added. Reading the
first kind from the curve keeps the sentence and the plot in agreement. The
examples differ a little from T30, which is a straight line fitted to part
of the fade and extended:

| Example, 48 kHz | Curve crosses −60 dB | T30 |
| --- | --- | --- |
| Small room | 0.38 s | 0.41 s |
| Concert hall | 1.91 s | 1.96 s |
| Cathedral | 4.59 s | 4.74 s |
| Reservoir | 24.1 s | 23.0 s |

## Choosing Manual

jrp decided on 26 December 2026 that changing from Auto (Estimated) or
Clip-safe (Static) to Manual takes over the calculated gain.

- **The rule.** Gain becomes the gain that was playing, so the level does
  not change. The exact value is kept, not the rounded one the box shows;
  rounding up could let Clip-safe's gain clip.
- **Where it applies.** The choice in Convolver's own window. A host's own
  menu, automation, presets and reopened projects keep the Gain they carry:
  an LV2 plug-in cannot write its own controls, and a restored project must
  sound as it was saved.
- **When there is nothing to take over** (no filter, or no gain could be
  worked out), Gain keeps its value.
- **A calculated gain above +24 dB**, the top of Gain's range, stops there.
  The filter plays quieter than before, and the note says so.
- **A calculated gain below −100 dB** cannot be taken over, because −100 dB
  would play the filter louder than before: a filter playing at −106 dB
  would jump by 6 dB. The window leaves Gain and Gain mode as they are, and
  the note says why: "Still Clip-safe: Manual cannot go as low as
  −106.0 dB." This is the filter banks plan's rule too (jrp, 26 December
  2026).
- **The earlier Manual gain** (jrp, 26 December 2026). The note under Gain
  reads "Taken from Clip-safe. Your earlier Manual gain was −6.0 dB.", or
  only its first sentence where Gain was still 0 dB. It stays until Gain,
  the mode or the filter changes, or the window closes, and is not saved.

**A risk to design out.** In VST3, Gain reaches the processor through the
host's queue while Gain mode goes to it directly. Sent as two changes, the
mode could arrive first and play the old Gain for a moment, which could be
30 dB louder. The processor must receive both together, or the new Gain
first. The test changes modes while a loud filter plays and checks that no
block is louder than before.

Host undo should take one step to restore both. VST3 can group edits; what
each host does with the group is to be checked, as is the Audio Unit's
pair of changes.

Where the host is playing back automation of Gain, that automation moves
Gain again afterwards, as it does after any change by hand.

## A filter too loud for the defaults

Pink noise averaging −20 dBFS through the engine at 0 dB, 48 kHz stereo,
26 December 2026. The first four reverbs are synthetic decaying noise with
a full-scale peak:

| Filter | Output average | Output peak | Auto's gain |
| --- | --- | --- | --- |
| 0.5 s reverb | +0.7 dBFS | +15.2 dBFS | −30.4 dB |
| 1.5 s reverb | +5.6 dBFS | +21.1 dBFS | −35.7 dB |
| 3.0 s reverb | +5.2 dBFS | +20.6 dBFS | −37.2 dB |
| 1.5 s reverb with direct sound | +4.3 dBFS | +18.7 dBFS | −34.3 dB |
| Convolver's Concert hall example | −20.3 dBFS | −5.6 dBFS | −8.4 dB |

Auto for everyone is not the answer. It also turns quiet filters up: a
test correction with 12 dB of headroom built in would play 11.4 dB louder
than designed.

jrp decided on 26 December 2026: Manual at 0 dB stays the default. When a
file chosen in the window becomes the filter that plays, Gain mode is
Manual, Gain is exactly 0 dB, and Auto's gain is below −12 dB, Convolver
changes Gain mode to **Auto (Estimated)**. The note under Gain says: "Set to Auto: this filter
would play about 36 dB too loud at 0 dB."

- The largest reduction any example needs is 9.9 dB, so every example
  plays as it does now. 12 dB is a judgement between that and the 30 dB or
  more of the reverbs measured.
- It covers Choose File, dropping a file, Recent Filters and the examples.
  It never acts on a reopened project, a preset (which has its own
  settings), Reload, Auto-Reload or a host's own controls.
- The mode is set before the filter is heard, never after a loud moment.
- Choosing Manual then takes over Auto's gain, and typing 0 plays the
  filter as it is.
- Someone who wants 0 dB for such filters must set it after each one they
  choose. That is the cost of not adding a setting for it.

![A loud reverb in Response at 560 × 640, with "Fades by 60 dB in 1.5 s." under the plot and the note "Set to Auto: this filter would play about 36 dB too loud at 0 dB."](2026-12-26-simpler-first-use/loud-reverb.png)

## Latency

jrp decided on 26 December 2026 that Latency is less prominent than Gain
and Mix, and how:

- It is one small line at the foot of the window, in the secondary text
  colour, with a menu that has no border.
- It stays easy to use: always in view, a click target at least as tall as
  the other menus, in the Tab order after Mix, opened and changed from the
  keyboard as they are, with the same focus ring, and still a menu named
  Latency to VoiceOver and Narrator.
- On Windows a real combo box is drawn without its border, so that the
  system still gives it its keyboard and Narrator behaviour. If that does
  not work well, a smaller standard combo box is used instead.
- Its note says the time it adds, as now, and nothing at 0 but "No added
  delay".
- Processor use appears only when it matters. While blocks run late (three
  within ten seconds, until ten seconds pass without one; jrp,
  27 December 2026), the problem offers the larger Latency that
  **Processing time** in **Details** already suggests. There is no permanent
  processor figure beside the menu: it would draw attention to the row that
  is meant to recede.

Contrast stays at least 4.5:1 for its text, as PLUG-123 set for labels.

## Problems

Message wording is not redesigned here. The rules stay: what was refused,
what still plays, the plain cause and the fix are always in view, and
technical detail stays under **Technical details**.

## Linux

The first Linux window
([PR #777](https://github.com/jrp2014/convolver/pull/777)) ships before this
work. It has the filter's name, the status, Bypass and Choose Filter.

- The rule for a loud filter belongs in the shared host code, so that
  window can use it: it acts when a file is chosen, and needs one line to
  say so.
- Taking over the calculated gain waits until that window has a Gain
  control; the host's own controls keep today's behaviour.
- **Try an Example** needs the examples in the Linux VST3 bundle, which
  carries none today, or the folder the package installs.
- Response and Latency do not affect it.

## Filter banks and outputs

- **A bank** (EDGE-4) has one Gain and one Gain mode. With **Match levels**
  on, choosing Manual sets Gain so that every matched filter keeps its
  level. With it off, Gain takes the playing filter's calculated gain, and
  the others change, because one Gain now serves them all. The
  [filter banks plan](2026-12-12-filter-banks-outputs-and-display.md#level-matching-and-blind-mode)
  has the formula, which for one filter is the rule above.
- Adding or replacing a filter that is not playing never changes Gain mode.
- **The Outputs panel** (EDGE-20) planned Mute, Solo and Adjust in
  Response's speaker row. The row goes, so those controls are in
  **Speakers** only.

## Steps and tests

1. **Pictures** at 560 × 640, for jrp to agree: macOS in Light and Dark,
   Windows in Light. They are in the sections above.
2. **Gain** in one pull request for both windows: taking over the
   calculated gain and the rule for a loud filter, in shared code with the
   windows' notes. It needs an independent review, because it changes what
   is heard.
3. **Layout** in one pull request for both windows: the empty window,
   Response's first view, the scroll cue and Latency.
4. **Guides**: the [window](../../use/plugin-window.md),
   [settings](../../use/plugin-settings.md) and
   [first sound](../../use/first-sound-in-a-host.md) pages with new
   screenshots, in step 3 or right after it.
5. **A newcomer** tries the release that has it (REL-3).

| Behaviour | Test |
| --- | --- |
| Taking over the gain | Shared tests for every mode, no filter, no gain, a gain above +24 dB (stops there) and one below −100 dB (Gain mode stays, with the reason); in each format, audio before and after the change is the same to within Gain's precision, and no block is louder during it |
| Host undo and automation | The adapter tests see one grouped edit in VST3, and a Gain written by the host still wins |
| Not outside the window | Gain mode changed by the host, a project and a preset leaves Gain alone in VST3, the Audio Unit and LV2 |
| The rule for a loud filter | Just either side of −12 dB; Gain at 0.1 dB; every way of choosing a file; a filter replaced while another loads; a project closed during a load |
| The empty window | Both buttons by pointer and keyboard; examples present and missing; after a first load fails |
| The first view | The window tests at every size and text scale: the finding is whole at 560 × 640 with no problem showing, and the fade is there exactly when the workspace has more beyond that edge |
| A reverb's first finding | Each row of its table, with the sentence's time equal to the plot's crossing; the figures still under **More about this filter** and in **Copy Data** |
| Latency | Keyboard, focus and accessible name on both systems, and the height of its click target |
| Light, Dark and high contrast | The window tests' pictures (Dark on macOS), and the contrast check |

## jrp's decisions

26 December 2026, each as recommended:

1. **A loud reverb at the defaults.** Manual at 0 dB stays the default,
   as he decided on 8 December 2026, with the
   [12 dB rule](#a-filter-too-loud-for-the-defaults). Not chosen: leaving
   Manual at 0 dB alone, or starting new instances in Auto.
2. **The earlier Manual gain.** Choosing Manual always takes over the
   calculated gain, and the note names the old value. Not chosen: taking
   over only where Manual was never set, or making Gain a trim on top of
   Auto, which would change what Gain means in saved projects.
3. **The first view.** **Plot shows**, the caption and the **Speaker** row
   leave it. This reverses his decision of 13 December 2026 to keep a
   speaker row in Response. Mute and Solo then take two clicks from there.
4. **Latency.** A small grey line at the foot, kept visible,
   keyboard-accessible and easy to click. Not chosen: today's size in grey,
   or moving it to **Details**.
5. **Dark on Windows.** The Windows window stays light and keeps its native
   controls; Dark is to be looked at separately. The system's standard
   controls have no supported dark style.
6. **The first finding for reverbs.** "Fades by 60 dB in …", with the
   technical figures one click away. It says "Estimated decay time" when
   the figure is extended from a shorter measured fade, and explains when
   no reliable estimate can be made.

He was asked about the last with Concert hall's T30, 2.0 s. The sentence
gives 1.9 s, read from the curve, for the reason
[above](#a-reverbs-first-finding).
