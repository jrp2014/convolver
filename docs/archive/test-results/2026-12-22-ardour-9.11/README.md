<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Ardour 9.11, the withdrawn 9.12 tag and the workarounds for older Ardour (HOST-25)

Recorded 22 December 2026, when the headless Ardour test moved from
Ubuntu 26.04's Ardour 9.0 package to Ardour's newest release built from
source. The [current test](../../../develop/plugin-testing.md#ardour-headless)
describes what runs now.

The test was first moved to the `9.12` tag, the newest tag in Ardour's
repository, made on 20 December 2026. Ardour's x42 then said on Ardour's tracker (issue 10605, 22
December 2026) that the tag had been removed and that there is no 9.12
release yet; at 17:43Z that day `git ls-remote` still listed it, at the
same commit, on both git.ardour.org and the GitHub mirror. Ardour's
release page, `https://ardour.org/whatsnew.html`, which Ardour's update
notice links to, announced 9.11, so the test builds the release that page
announces, and the results below were repeated on 9.11. The 9.12 tag's
results are kept after them.

## Ardour 9.11

### Setup

- Ardour 9.11, tag `9.11` (`4f6d47e`, the same commit on git.ardour.org and
  the GitHub mirror), cloned from the GitHub mirror and built on Ubuntu
  24.04 x86-64 (4 cores, GCC 13) by an earlier revision of
  `tests/plugins/ardour_build.py build` with `./waf configure --with-backends=dummy,alsa --libjack=weak
  --optimize --no-phone-home --no-nls --no-lxvst`, nothing added: it
  compiles as tagged. The build took 23 minutes; the installed programs
  load libraries from 169 Ubuntu packages. The script's final form, which
  clones from git.ardour.org, first built 9.11 end to end in CI: the VST3
  workflow's Ardour job on `b11f5ef`
  ([job 157918415885](https://github.com/jrp2014/convolver/actions/runs/51135706127/job/157918415885)),
  25 minutes to build, then every case passed, worst error 4.89e-8.
- Convolver at `980aae6` plus this change, Release, FFTW backend, VST3 SDK
  `v3.8.1_build_84`.

### Results

| Check | Outcome |
| --- | --- |
| LV2 test, all six cases | Passed; worst error 5.17e-8 |
| VST3 test, the four cases kept | Passed; worst error 5.68e-8 |
| VST3 mono on a Flexible-I/O track | Ardour gave 1 in, 1 out (insert 1 in, 1 out); error 2.2e-8 |
| VST3 crossover (2 in, 6 out), Flexible-I/O | 2 in, 2 out; the export was silent (worst error 0.109); Convolver's log: `Started at 48000 Hz, 2 in, 2 out` and the filter refused for 2 outputs |
| VST3 crossover, 6 outputs and 2 input pins set by hand (`customize_plugin_insert`, the test as it stood before this change) | Never started with 6 outputs within 10 s |
| `ardour9-new_session` (1, 2 or 6 channels), 30 times, twice (the second series in the independent review of PR #778) | 27 failed (26 aborted, 1 crashed with a segmentation fault), then 24 aborted |
| The same with `ARDOUR_NO_PATCHFILES=1`, 30 times, twice | 0 failed |
| `ardour9-lua` running `ardour_reopen.lua` on a saved session, 20 times, twice | 4, then 12 aborted |
| The same with `ARDOUR_NO_PATCHFILES=1`, 20 times, twice | 0 aborted |
| `ardour9-export`, 50 times each of the VST3 mono session and the LV2 crossover session at Latency 256 | 100 exit status 0 |
| VST3 parameter names in Ardour's list | Gain, `hidden`, Mix, `hidden`, Bypass, as on 9.0 |

## The withdrawn 9.12 tag

### Setup

- The `9.12` tag (`886b88f`), built on Ubuntu 24.04 x86-64 (4 cores,
  GCC 13) with `./waf configure --with-backends=dummy,alsa --libjack=weak
  --optimize --no-phone-home --no-nls --no-lxvst`, after adding
  `libs/pbd/pbd/serializable_list.h` from Ardour's `531e02a`: the tag does not
  compile without it (`types.h` includes it; the release commits `17a0b48`
  and `7689071` removed the file and put the include back). The headless
  tools alone built in 5 min 25 s; the rest of Ardour in 14 min 49 s more;
  the installed folder is 120 MB.
- Convolver at `980aae6` plus this change, Release, FFTW backend, VST3 SDK
  `v3.8.1_build_84`.

### Results

| Check | Outcome |
| --- | --- |
| LV2 test, all six cases | Passed twice; worst error 5.53e-8, then 5.41e-8 |
| VST3 test, the four cases kept | Passed; worst error 6.28e-8 |
| VST3 mono on a Flexible-I/O track | Ardour gave 1 in, 1 out (natural streams and insert 1 in, 1 out); error 2.24e-8, 2.1e-8, 2.08e-8 in three runs |
| VST3 mono on a Strict-I/O track | 1 in, 1 out at once, with no declined empty layout (9.0 declined one first) |
| VST3 mono, outputs set to 1 by hand, waiting for a new `Started at ... 1 out` | Failed: the plug-in already ran 1 in, 1 out, so it did not start again within 10 s. The hand-set cases were dropped. |
| VST3 crossover (2 in, 6 out), Flexible-I/O | 2 in, 2 out; the export was silent (worst error 0.106, the output peak) |
| VST3 crossover, 6 outputs and 2 input pins set by hand (`customize_plugin_insert`) | Never started with 6 outputs within 10 s; the Convolver log shows only `Started at 48000 Hz, 2 in, 2 out` and no declined offer |
| `ardour9-export` of the VST3 mono session, 40 times | 40 exit status 0, all 40 exports identical |
| `ardour9-export` of the LV2 crossover session at Latency 256, 60 times | 60 exit status 0 |
| `ardour9-new_session` (1, 2 or 6 channels), 30 times | 27 aborted (status 134) with `FATAL: exception not rethrown`, each after `Error parsing MIDI patch file .../Roland_Bass&Drums_Expansion.midnam`; the session was written first |
| The same with `ARDOUR_NO_PATCHFILES=1`, 30 times | 0 aborted |
| `ardour9-lua` running `ardour_reopen.lua` on a saved session, 20 times each on two builds of 9.12 (the independent review of PR #778) | 5 and 4 aborted with `FATAL: exception not rethrown`, and three full test runs (LV2 twice, VST3 once) each failed at a reopening |
| The same with `ARDOUR_NO_PATCHFILES=1`, 20 times | 0 aborted |
| The tests with `ARDOUR_NO_PATCHFILES=1` for every Ardour process: LV2 three times, VST3 once | All passed, 22 reopenings without an abort; worst error 5.51e-8 for LV2, 5.24e-8 for VST3 |
| VST3 parameter names in Ardour's list | Gain, `hidden`, Mix, `hidden`, Bypass, as on 9.0 |

## What the test needed for older Ardour

The section of
[`plugin-testing.md`](../../../develop/plugin-testing.md#ardour-headless) that
described Ardour 8.4 and 9.0, as it stood at `980aae6`, follows; only its
links were changed to work from here.

> A job of the LV2 workflow and one of the VST3 workflow play the plug-in in
> Ardour, a full DAW whose LV2 and VST3 hosts are its own code rather than
> lilv's, Steinberg's or JUCE's (HOST-5, HOST-9). Each is a job of its own,
> not a CTest test, because it needs Ardour, a large package that the other
> jobs do not install.
> [`tests/plugins/ardour_tests.py`](../../../../tests/plugins/ardour_tests.py) uses Ardour's
> headless tools from Ubuntu's `ardour` package (Ardour 9 on Ubuntu 26.04
> in CI; it also finds Ardour 8's tools, which CI used until 20 November
> 2026); the bundle it is given, `convolver.lv2` or `Convolver.vst3`, chooses
> the format. Its cases are [first-use fixtures](../../../develop/plugin-testing.md#plug-in-comparisons)
> at a Latency:
>
> | Format | Cases |
> | --- | --- |
> | LV2 | Mono (1 in, 1 out) at Latency 0 on both kinds of track; the stereo cross-feed (2 in, 2 out) at Latency 0 on a Strict-I/O track; the crossover (2 in, 6 out) at Latency 0; the stereo cross-feed at 1024 and the crossover at 256 |
> | VST3 | The stereo cross-feed at Latency 0 on a Strict-I/O track and at 1024; mono at Latency 0 on a Strict-I/O track, on a Flexible-I/O track as Ardour sets it up (Convolver's 2 in, 2 out, the mono filter on each channel; EDGE-3), and with the plug-in's channels set by hand, outputs only and outputs with input pins |
>
> A track the script adds is Flexible-I/O unless the case asks for
> Strict-I/O (`Route::set_strict_io`), which is what Ardour's window gives a
> new track by default (the `strict-io` preference) and which keeps the
> track's channel count through its plug-ins. On a Strict-I/O track, both
> formats play mono and stereo as they are: for the VST3, Ardour then gives
> the plug-in as many outputs as the track has channels (`enable_io`, which
> does not mask the request). On a mono track the Convolver log said 1 in,
> 1 out on Ardour 8.4. On 9.0 it first said "Refused the host's channel
> layout: it has 0 input and 0 output channels", from the masked
> `request_bus_layout` described below, which 9.0 makes on every kind of
> track before `enable_io`; then 2 in, 1 out, the second input ignored
> ([run 44931897154](https://github.com/jrp2014/convolver/actions/runs/44931897154)
> at `28dec71`, which prints those lines for every case). The Strict-I/O cases played on
> Ardour 8.4 locally and on 9.0 in the Ardour jobs at `3627960` on
> 21 November 2026: the VST3's stereo within 2.6e-8 and mono within 2.05e-8
> of the oracle ([run 44928692792](https://github.com/jrp2014/convolver/actions/runs/44928692792)),
> the LV2's stereo within 2.9e-8 and mono within 2.06e-8
> ([run 44928692781](https://github.com/jrp2014/convolver/actions/runs/44928692781)).
> A crossover cannot play on one in
> either format, since the insert keeps 2 outputs (tried on Ardour 8.4: both
> exports differed from the oracle by about the output peak), so the
> crossover cases run on Flexible-I/O tracks. On a Flexible-I/O track, with
> its automatic pin configuration, Ardour runs Convolver's VST3 with 2 in
> and 2 out (HOST-10): on a mono track it feeds the one input to both, so a
> crossover filter plays silence, and a mono filter plays on each of the two
> channels (EDGE-3; the `mono` case without a Pin Mode checks it). Ardour 8 keeps a VST3 plug-in's
> default buses. Ardour 9 asks for the track's inputs and, unless they are set
> by hand, as many outputs (`request_bus_layout` in its `vst3_plugin.cc`, which
> 8.12 lacks), but 9.0 masks each request with the bus's default width, 2 for
> Convolver (the function is unchanged in 9.1, 9.5 and 9.10 and on Ardour's
> master branch, read on 21 November 2026): a mono request (`kMono`, bit 19) arrives as an arrangement with
> no channels, which Convolver refuses, and a wider one as stereo. The Ardour
> job showed the mono case so at `4a7d4f0` on 21 November 2026
> ([run 44910071468](https://github.com/jrp2014/convolver/actions/runs/44910071468)):
> "it has 0 input and 0 output channels" in the Convolver log, then 2 in, 2 out
> and silence. Set by hand, as the Pin Connections window's Manual Config
> does (`Route::customize_plugin_insert`, which the script calls for the two
> mono VST3 cases), Ardour gives the plug-in a mono output and the mono
> example plays. Ardour 8's window can set only the outputs for a VST3 (its
> "Audio Input Pins" setting is for plug-ins whose inputs can change, which
> 9.0 extends to VST3), so one case sets the outputs to 1 and leaves the
> input pins as Ardour has them (2), and the other sets the input pins to 1
> as well. Ardour 8.4 restarts the plug-in with the new outputs a little
> after `customize_plugin_insert` returns, and runs it with the old ones
> meanwhile. Until PLUG-42, a preset loaded in between was judged against
> 2 in, 2 out and refused (the log said "Not loaded"); it was not tried again
> when the plug-in restarted at 2 in, 1 out, so the session saved the refusal
> and the export was silent. Before the script waited for the restart, this
> happened locally on 21 November 2026:
>
> - in 5 of 9 runs with the input pins set as well;
> - in 2 of 3 runs with the outputs only, on this branch at `d7a217b`
>   (main at `e71e77f` merged in);
> - in 2 of 4 runs with the outputs only, with #252's changes (`4ba9673`).
>
> A user sees the change in the window before choosing a filter. So the
> script now waits, after setting the channels, until the Convolver log says
> the plug-in started with the new outputs (by the first 50 ms poll each
> time on 8.4). With the
> wait, both cases played within 2.6e-8 of the oracle, locally on 8.4:
>
> - in five runs on `d7a217b`'s VST3;
> - in three runs of every VST3 case with #252's changes (`4ba9673`).
>
> The log said 2 in, 1 out with the second input ignored (outputs only), or
> 1 in, 1 out. The guide asks only for the outputs: that is all Ardour 8's
> window can set for a VST3, and on Ardour 9 the input pins make no
> difference to what plays. On Ardour 9.0 both played, within 2.1e-8 (outputs only)
> and 1.9e-8 (input pins as well) in the Ardour job at `75b615b`
> ([run 44915756335](https://github.com/jrp2014/convolver/actions/runs/44915756335))
> and within 2.14e-8 and 2.05e-8 at `3627960`
> ([run 44928692792](https://github.com/jrp2014/convolver/actions/runs/44928692792)),
> and again at `28dec71`
> ([run 44931897154](https://github.com/jrp2014/convolver/actions/runs/44931897154)),
> whose log lines show, in both, the refused request, then 2 in, 2 out, then
> 1 in, 1 out.
>
> PLUG-42 keeps such a preset when no other filter plays, and plays it at
> the restart. To check that, the wait was switched off in a local copy of
> the script and the whole VST3 test run four times on 8.4 with PLUG-42's
> VST3 (`42c2f2a`, 21 November 2026): every case of every run matched the
> oracle (worst 5.96e-8; the two hand-set mono cases within 2.75e-8). In
> one run the outputs-only case met the race: the log says "Request 1:
> Loaded a filter for 48000 Hz, 1 in, 1 out. It does not suit the host's
> present configuration, so it is kept until it does", then "Started at
> 48000 Hz, 2 in, 1 out ... Playing a filter for 48000 Hz, 1 in, 1 out",
> and the export matched within 2.17e-8. The script keeps the wait, since a
> user sees the change before choosing a filter.
> The crossover set by hand (2 in, 6 out) still got 2 outputs on Ardour 8.4
> and played silence, so the VST3 crossover is not run; for Ardour 9 that
> it gets 2 outputs too comes from reading `request_bus_layout`, not from a
> run. The script prints
> Ardour's natural streams, its count of the plug-in's pins (2 in, 2 out in
> every VST3 case, even when the plug-in runs 2 in, 1 out), and the insert's
> channels on the track side, for the record; the export, checked against
> the oracle, is what the test asserts. For every case it prints the layout
> lines the Convolver log gained while recording and while exporting (`Started at`, and any
> declined offer, `The host offered ...`), which say what the plug-in was given, and the whole log
> when the export fails. Ardour, 8.4 and 9.0 alike, names every VST3
> parameter that cannot be automated (Gain mode and Latency) "hidden" and
> leaves it out of its generic controls, while its LV2 host lists all four
> settings by name; the script prints each input parameter's name, and finds
> the VST3 Latency parameter by its shape: the one input with as many entries
> as the Latency menu. For each case:
>
> 1. `convolver-preset` makes a preset from the fixture's filter: an LV2
>    preset bundle on `LV2_PATH`, or a `.vstpreset` in
>    `~/.vst3/presets/Convolver/Convolver/`, where Ardour lists VST3 presets
>    (`HOME` is a temporary folder). For VST3, Ardour's
>    `ardour-vst3-scanner` first indexes the bundle in `~/.vst3`, as Ardour's
>    window does when it finds a new one; the headless tools list only
>    indexed plug-ins, and only while the module is older than the index in
>    whole seconds, so the test dates its copy of the bundle a minute back
>    (a bundle built in the same second as the scan was listed as nothing,
>    intermittently, in CI). `ardour9-new_session` makes a session whose master bus
>    has one channel per plug-in output.
> 2. [`ardour_session.lua`](../../../../tests/plugins/ardour_session.lua), run by
>    `ardour9-lua` on Ardour's Dummy backend, adds a track with the plug-in,
>    loads the preset from Ardour's preset list and sets the case's Latency
>    through Ardour's parameter; within 10 seconds Ardour must report that
>    latency for the plug-in, without the session being reopened. It records
>    the backend's white noise onto the track, turns off the region's fades
>    and bypasses the panners. It then starts the take 9600 frames into the
>    session, after the ramp Ardour's gain stages make at the start of an
>    export (0.3 % low after 1000 frames), and saves the session.
> 3. [`ardour_reopen.lua`](../../../../tests/plugins/ardour_reopen.lua), a second
>    `ardour9-lua` process, reopens the session: the restored plug-in must
>    report the Latency the session was saved with. At Latency 0, the
>    default, this shows nothing; the 256 and 1024 cases test the restore.
> 4. `ardour9-export`, a third process, restores the session, plug-in state
>    and Latency included, and exports it offline with Ardour's latency
>    compensation.
> 5. The export must match the direct double-precision oracle applied to the
>    recorded take within 1e-5, with no offset (Ardour compensates the latency
>    the restored plug-in reports, so a session saved at Latency 1024 plays in
>    time) and with the whole tail.
>
> The worst error was 4.7e-8 when the test was written (Linux, Ardour 8.4)
> and at most 3.42e-8 in three runs with Ardour 9.0 on 20 November 2026. With
> the Latency cases and the VST3, in CI with Ardour 9.0 on 21 November 2026
> (`9fe6333`), it was 5.05e-8 for LV2 and 4.68e-8 for VST3.
>
> Ardour 9 takes the new track's route group as an empty `ARDOUR.RouteGroup()`,
> as its own scripts pass, where Ardour 8 took `nil`; given `nil`, Ardour 9's
> Lua tool crashed (HOST-7), so the script passes each version its form.
>
> The LV2 and VST3 tests set `ARDOUR_NO_PATCHFILES=1` only for
> `ardourN-new_session` (HOST-8). These audio sessions need no MIDI instrument
> names. Ardour 9.0 can abort while shutting down its MIDI patch loader after
> writing the session, before loading Convolver. This happened for 7 of 11
> sessions in five CI runs on 20 November 2026. Session creation must now
> exit successfully. The test also fails if glibc prints
> `FATAL: exception not rethrown` on standard error even when the main thread
> exits with status zero.
> [`ardour_harness_tests.py`](../../../../tests/plugins/ardour_harness_tests.py)
> checks these rules in pre-commit. Scanning, recording, reopening and
> exporting keep their usual environment.
>
> Ardour 8.4's export sometimes corrupts its heap and aborts at the end
> ("double free or corruption") when a track has a plug-in, whichever plug-in
> it is. On 2026-11-06, with the mono session, this happened in 4 of 40
> exports with Convolver, 3 of 30 with Ardour's own a-delay plug-in instead
> and 3 of 30 with Convolver and no filter loaded, and in none of 40 with no
> plug-in; valgrind found no error in Convolver. The corrupted heap can also
> leave the export hung (once in about 100 exports). So an export that Ardour
> kills by a signal, or that has not finished after 2 minutes, is tried again,
> up to three attempts in all, and each retry is a warning in the log and, in
> CI, an annotation on the run. Any other failure, and any difference from the
> oracle, fails at once. A failing comparison prints the shift at which the
> export matches best and the region's position in the session file; one
> local export came out 16 frames early, unexplained so far (HOST-6).
