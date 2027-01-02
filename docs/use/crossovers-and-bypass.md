<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Crossovers, Bypass and Mix: protect your tweeters

[Using Convolver](README.md) · [Plug-in settings](plugin-settings.md) · [Check a crossover in a host](check-a-crossover-in-a-host.md)

For anyone who uses the Convolver plug-in as an active crossover: why sound
that has not been through the filter can damage a tweeter, when Bypass and Mix
let it through, and how to stay safe.

**In short:**

- When each of Convolver's outputs feeds its own amplifier and speaker driver,
  the filter is what keeps bass out of the tweeter. Bypass, and Mix below
  100%, can play the input without it. Even at 100% wet, Width can mix bass
  into the tweeter's channel.
- For the crossovers it recognises, Convolver plays silence under Bypass and
  only the filtered sound at any Mix, and Width does nothing.
- It cannot recognise them all. **With any filter that protects a driver, tick
  [Never play unfiltered sound](#never-play-unfiltered-sound)** in Convolver's
  window. Without it, keep **Bypass off**, **Mix at 100%** and **Width at
  100%** (As recorded). To stop the sound, use the host's mute.
- A host that switches the effect off can still send the music around
  Convolver, straight to the amplifiers.

**Status:** the tick box is in the window on macOS (VST® 3 and Audio Unit),
Windows (VST3) and Linux (VST3). LV2 obeys a box ticked in the project or
preset but has no control to change it
([limitations and open work](../../TODO.md#documented-limitations)).

Contents: [does this affect you](#does-this-affect-you) ·
[why it is a problem](#why-unfiltered-sound-is-a-problem) ·
[what plays](#what-bypass-and-mix-play) ·
[what Convolver cannot recognise](#what-convolver-cannot-recognise) ·
[the tick box](#never-play-unfiltered-sound) ·
[check your filter](#check-your-own-filter) · [stay safe](#stay-safe) ·
[older projects](#projects-saved-with-an-earlier-version) ·
[questions](#questions)

## Does this affect you

| Your setup | At risk? |
| --- | --- |
| Headphones, or ordinary speakers on a stereo amplifier | No. The crossover inside the cabinet still protects the tweeter, and Bypass plays the music as it was |
| Powered speakers with one input each | No, for the same reason |
| Convolver splits the sound into bands, and each output feeds its own amplifier and driver (an active crossover) | **Yes.** Nothing but the filter keeps bass from the tweeter, unless a capacitor or a limiter is wired before it |
| Convolver feeds a subwoofer beside ordinary speakers | Little risk of damage, but under Bypass the subwoofer would get the whole range |

## Why unfiltered sound is a problem

A tweeter is small and light, built for high frequencies only. Music carries
most of its power lower down. With the filter in place the tweeter gets only
the treble it can handle. Without it, two things can happen, at a high level
within seconds:

- its thin voice coil takes far more power than it was made for, and burns out;
- its diaphragm is driven to move much further than it can, and tears or
  sticks.

The step is large. A crossover that turns the bass down by 60 dB lets a
thousandth of its voltage through, and Bypass would put it back at full level.
Bypass ignores Gain as well, so a filter you had turned down gives way to the
input at its own, higher level.

Mix does the same in part. At Mix 90% a tenth of the input, 20 dB down, is
added to every output that has a dry signal: far more bass than the crossover
lets through.

Width does it another way. It mixes a filter's two outputs, which for a reverb
makes the sound narrower or wider. Where one output is a woofer's and the other
a tweeter's, it puts the woofer's bass into the tweeter. Measured in REAPER
with a mono two-way crossover of 2 inputs and 2 outputs, Bypass off and Mix at
100%: a 60 Hz tone that the tweeter's output did not play at Width 100% came
out of it at half the level the woofer had at Width 100% when Width was 0%,
and at a quarter of that level at 200%.

With room correction or a reverb none of this matters: the input is ordinary
music, on its way to ordinary speakers.

## What Bypass and Mix play

Convolver looks at the filter each time it loads one. Bypass plays the input,
and Mix adds it, only when **both** of these hold:

1. The filter has as many inputs as outputs.
2. Every output is fed by the input of the same number: output 1 by input 1,
   output 2 by input 2 and so on, whatever else feeds it.

Otherwise some output carries another channel's sound, as a crossover's do, and
its own input may be full-range music meant for another driver. Then Bypass
fades to silence and Mix has no effect.

| Filter | Bypass | Mix below 100% |
| --- | --- | --- |
| Stereo room correction, 2 in, 2 out | The input | Adds the input |
| True-stereo reverb, 2 in, 2 out | The input | Adds the input |
| Three-way stereo crossover, 2 in, 6 out | Silence | No effect |
| Two-way stereo crossover, 4 in, 4 out, fed from inputs 1 and 2 | Silence | No effect |
| Left and right swapped | Silence | No effect |
| One input copied to several outputs | Silence | No effect |
| One output that nothing feeds | Silence | No effect |

The last three may protect nothing. Convolver cannot tell, and silence is the
safer mistake.

What counts is the filter, not the track. A 2→6 crossover on a six-channel
track is still silent under Bypass, and a stereo correction on a track with six
inputs and two outputs bypasses to inputs 1 and 2.

**A trace of sound does not count.** An input that reaches an output at least
40 dB weaker than everything that output plays is not feeding it. Without this,
the faint noise in a channel that a design program left empty would look like a
feed, and bring full-range Bypass back. Noise in a 24-bit or float IR file stays
far below that level. In a long 16-bit file (65,536 samples or more) it can add
up to more, so export crossovers at 24 bits or in float, or leave the unused
routes out of the `.cfg`.

## What Convolver cannot recognise

Convolver reads the filter, not your wiring. These filters feed every output
from its own input, exactly as room correction does, so **Bypass, and Mix below
100%, send full-range sound to their outputs**:

| Filter | Example | Why it looks harmless |
| --- | --- | --- |
| A crossover that sums several inputs into every output | A mono two-way with 2 inputs and 2 outputs | Output 2, the tweeter, is fed by input 2 as well as input 1 |
| One driver's filter by itself | A tweeter's filter with 1 input and 1 output, or a pair's with 2 and 2 | It is a filter from input 1 to output 1, like any equaliser |
| A filter that feeds each driver from its own input | 4 inputs and 4 outputs, on a track that already copies left and right to channels 3 and 4 | Every output has its own input. An IR file with several channels, chosen without a `.cfg`, plays this way too |

On a two-input, two-output crossover, Width can also mix the low band
into the high output. This can happen at 100% wet with Bypass off.

A guess from the filter's sound would not settle it: a tweeter's filter and an
effect that removes bass on purpose can hold the same numbers.

If you can, use one `.cfg` for all the drivers, with more outputs than inputs,
such as [2 in, 6 out](configuration.md#a-crossover-example). Convolver always
recognises that, as the counts differ.

## Never play unfiltered sound

This box is in Convolver's window, under **Show: Speakers** (named **Outputs**
while no output has a name); [on Linux](plugin-window.md#on-linux) it is at the
bottom of the window. While it is ticked, whatever the filter:

- Bypass plays silence;
- Mix below 100% adds nothing unfiltered;
- Width does nothing, so it cannot mix one speaker's sound into another's;
- an instance with no filter plays silence.

It starts unticked, is saved with the project, and stays when you load another
filter. Unticking it asks first. A preset that does not record it leaves it as
it is. If a project or preset unticks it, the window says so.

It cannot help when the host takes Convolver out of the signal path, by its own
bypass or by switching the effect off
([two kinds of bypass](plugin-settings.md#two-kinds-of-bypass)).

## Check your own filter

Do this with the amplifiers off. While the host plays, switch Convolver's
Bypass on (for the Audio Unit, the host's bypass button) and read
[Status](plugin-status.md):

| Status | What it means |
| --- | --- |
| `Bypassed: silent, as the filter's inputs and outputs differ.` | Recognised: Bypass and Mix play nothing unfiltered |
| `Bypassed: silent, as not every output is fed by its own input.` | The same |
| `Bypassed: silent, as you chose never to play unfiltered sound.` | The box is ticked |
| `Bypassed: the input plays unfiltered.` | **Not protected.** If the filter protects a driver, tick **Never play unfiltered sound** |

Convolver's window shows it with Bypass off too. For a filter it recognises,
the Mix slider is dimmed and a note under it says that Mix has no effect and
bypass plays silence. **Output routing**, under **Technical details** in the
[window](plugin-window.md), lists the inputs that feed each output. The LV2
plug-in shows neither. For it, run
[`convolver --inspect filter.cfg`](command-line-checks.md), which lists each
path's `in` and `out`, counted from 0. If the counts are the same and every
output has a path from its own number (`in: 0  out: 0`, `in: 1  out: 1` and so
on), take it that Convolver does not recognise the filter.

## Stay safe

- Tick **Never play unfiltered sound**. It also turns
  [Width](plugin-settings.md#width) off, which could mix one speaker's sound
  into another's. If the box is unavailable, keep **Bypass off**, **Mix at
  100%** and **Width at 100%**. Keep all three out of automation and off
  control surfaces.
- To silence the speakers, mute the track or turn the amplifiers down. Don't
  switch the effect off or take it offline: some hosts then route the music
  around Convolver ([two kinds of bypass](plugin-settings.md#two-kinds-of-bypass)).
- Choose the filter before you switch the amplifiers on. Until you do, an
  instance with as many inputs as outputs passes its input, unless the box is
  ticked.
- After changing a filter, a route or the host's settings, switch the
  amplifiers on at a low level first.
- To hear what room correction adds to a crossover, don't compare with Bypass.
  Compare two crossover files, one with the correction and one without
  ([how](compare-two-filters.md#hear-what-a-correction-does)).
- Ask your speaker's or amplifier's maker about a protection capacitor or a
  limiter for the tweeter. It also covers what no plug-in can, such as a crash
  or a wrong cable.

**When a filter does not load,** what plays depends on what came before:

- With no earlier filter, Convolver
  [plays silence](plugin-settings.md#when-no-filter-plays), in bypass and at
  any Mix.
- With another filter already playing, a file you choose that fails or does
  not suit the track is refused, and **the earlier filter plays on**. If that
  one was room correction, full-range sound still reaches every output. Status
  says so (`Load failed, previous filter kept: …`).

So read Status, and check that the window names your crossover, before you
switch the amplifiers on.

## Projects saved with an earlier version

Releases up to 1.4.99 looked only at the counts, so Bypass and Mix
sent unfiltered sound through every crossover with as many inputs as outputs.
A project saved with one keeps its settings, but later versions play it by the
rule above:

- saved with Bypass on, it now opens silent: switch Bypass off to hear it;
- saved with Mix below 100%, it now plays only the filtered sound, which can
  change the level and tone you had.

## Questions

**Why is Bypass silent for my channel swap or upmix?** It fails the second
test above, as a crossover does. To hear the track without it, switch the
effect off in the host, if no driver depends on the filter.

**Can I turn the protection off?** Not for a crossover Convolver recognises:
unticking the box leaves the rule above. For a comparison with the unfiltered
track, use the host's own switch, if no driver depends on the filter.

**Does the command line do this too?** `convolver` has no Bypass or Mix: it
always plays the filter alone.

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
