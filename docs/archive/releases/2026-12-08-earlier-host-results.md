<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Earlier host and candidate results

> **Archived 8 December 2026** (DOC-80); 1.0.0's results added 10 December
> 2026, when 1.2.7's replaced them, 1.2.7's on 12 December 2026, when
> 1.2.19's replaced them, 1.2.19's on 13 December 2026, when 1.3.22's
> replaced them, 1.3.22's on 19 December 2026, when 1.4.14's replaced
> them, 1.4.14's on 20 December 2026, when 1.4.31's replaced them, 1.4.31's on 21 December 2026, when 1.4.53's replaced them, 1.4.53's on 24 December 2026, when 1.4.71's replaced them, 1.4.71's on 26 December 2026, when 1.4.99's replaced them, and 1.4.99's on 28 December 2026, when 1.5.0's replaced them. The [status page](../../project/status.md)
> listed every package's result in its feature table, its checks left and its
> performance notes. It now keeps the newest result for each, those of the
> newest published release's files, and the older results moved here unchanged apart
> from relative links and the start of each sentence. Each names the build
> it was run on; none stands for a later build.

## VST3 in a named host

From the "Named host" column of the status page's VST3 row, after the
1.5.0 result (1.4.99's moved 28 December 2026, 1.4.71's 26 December 2026, 1.4.53's 24 December 2026, 1.4.31's 21 December 2026, 1.4.14's 20 December 2026, 1.3.22's 19 December 2026, 1.2.19's 13 December 2026, 1.2.7's 12 December 2026,
1.0.0's 10 December 2026):

In REAPER 7.86 on Apple silicon, the signed 1.4.99, installed from its installers, rendered, saved and reopened the stereo example as its `expected.wav` has it, three times natively, the first while `auval` ran in another process, and once under Rosetta; after upgrading the published 1.4.71 it reopened a project saved with it with its echo and Gain, played a configuration list's entry for each rate with the window closed, also after reopening without its files, and `formats.txt`'s entries at both rates and its crossover on a six-channel track, where the window named the outputs Out 1 to Out 6, saved and reopened a project holding the Reservoir example, and kept to the screen when its window reopened nearly full-screen ([record](../reviews/2026-12-26-release-evidence-1.4.99.md#host-smoke-test)). In REAPER 7.86 x64 on Windows 11 on Arm at 200% scaling, setup stopped while REAPER held the plug-in and upgraded 1.4.80 once it was gone, and the window's keyboard, typed Gain and high-contrast changes passed ([record](../reviews/2026-12-26-release-evidence-1.4.99.md#windows-by-hand)).

In REAPER 7.86 on Apple silicon, the signed 1.4.71, installed from its installers, rendered, saved and reopened the stereo example as its `expected.wav` has it, natively while `auval` ran in another process, and under Rosetta; after upgrading the published 1.4.53 it reopened a project saved with it with its echo and Gain, played a configuration list's entry for each rate with the window closed, and `formats.txt`'s crossover on a six-channel track, where the window named the outputs Out 1 to Out 6, and saved and reopened a project holding the Reservoir example ([record](../reviews/2026-12-24-release-evidence-1.4.71.md#host-smoke-test)).

In REAPER 7.86 on Apple silicon, the signed 1.4.53, installed from its installers, rendered, saved and reopened the stereo example as its `expected.wav` has it, three times natively, the first under `auval`'s load, and once under Rosetta; after upgrading the published 1.4.31 it reopened a project saved with it with its echo and Gain, played a configuration list's entry for each rate with the window closed, also after reopening without its files, and `formats.txt`'s entries at both rates and on a six-channel track, where the window named the outputs Out 1 to Out 6, and saved and reopened a project holding the Reservoir example ([record](../reviews/2026-12-21-release-evidence-1.4.53.md#host-smoke-test)).

In REAPER 7.86 on Apple silicon, the signed 1.4.31, installed from its installers, rendered, saved and reopened the stereo example as its `expected.wav` has it, three times natively, the first under `auval`'s load, and once under Rosetta; after upgrading the published 1.4.14 it reopened a project saved with it with its echo and Gain, played a configuration list's entry for each rate with the window closed, also after reopening without its files, and `formats.txt`'s entries at both rates and on a six-channel track, and saved and reopened a project holding the Reservoir example ([record](../reviews/2026-12-20-release-evidence-1.4.31.md#host-smoke-test)).

In REAPER 7.86 on Apple silicon, the signed 1.4.14, installed from its installers, rendered, saved and reopened the stereo example as its `expected.wav` has it, three times natively, the first under `auval`'s load, and once under Rosetta; after upgrading the published 1.3.32 it reopened a project saved with it with its echo and Gain, played a configuration list's entry for each rate with the window closed, also after reopening without its files, and `formats.txt`'s entries at both rates and on a six-channel track, and saved and reopened a project holding the Reservoir example from the shared Try an Example filters ([record](../reviews/2026-12-19-release-evidence-1.4.14.md#host-smoke-test)).

In REAPER 7.86 on Apple silicon, the signed 1.3.22, installed from its installers, rendered, saved and reopened the stereo example as its `expected.wav` has it, three times natively and once under Rosetta; it reopened a project saved with 1.2.19 with its echo and Gain, played a configuration list's entry for each rate with the window closed, also after reopening without its files, and `formats.txt`'s entries at both rates and on a six-channel track, and saved and reopened a project holding the Reservoir example ([record](../reviews/2026-12-13-release-evidence-1.3.22.md#host-smoke-test)).

In REAPER 7.86 on Apple silicon, the signed 1.2.19, installed from its installers, rendered, saved and reopened the stereo example as its `expected.wav` has it, three times natively, the first under `auval`'s load, and once under Rosetta; it reopened a project saved with 1.2.7 with its echo and Gain, and played a configuration list's entry for each rate with the window closed, also after reopening without its files, naming each entry by its folder, and `formats.txt`'s entries at both rates and on a six-channel track ([record](../reviews/2026-12-12-release-evidence-1.2.19.md#host-smoke-test)).

In REAPER 7.86 on Apple silicon, the signed 1.2.7, installed from its installers, rendered, saved and reopened the stereo example as its `expected.wav` has it, three times natively, the first under `auval`'s load (ROBUST-16), and once under Rosetta; it reopened a project saved with 1.0.0 with its echo and Gain, and played a configuration list's entry for each rate with the window closed, also after reopening without its files, and `formats.txt`'s entries at both rates and on a six-channel track ([record](../reviews/2026-12-10-release-evidence-1.2.7.md#host-smoke-test)).

In REAPER 7.86 on Apple silicon, the signed 1.0.0, installed from its installers, rendered, saved and reopened the stereo example as its `expected.wav` has it, natively and under Rosetta, once natively with a silent render after reopening (ROBUST-16), and reopened a project saved with 0.23.2 with a largest difference of 0 from 0.23.2's render ([record](../reviews/2026-12-06-release-evidence-1.0.0.md#host-smoke-test)).

An unsigned 0.23.0 build rendered, saved and reopened the stereo example as
its `expected.wav` has it, natively and under Rosetta, and reopened a
project saved with 0.22.87; the signed 0.22.87 reopened a project saved with
0.22.79 with its echo and Gain, and kept the working filter without a
dropout when refusing a wrong-rate preset; the signed 0.22.79 rendered the
echo and repeat examples as expected and reopened the project frame for
frame (measured, not listened to), as the signed 0.22.68 did; the signed
0.22.27 and 0.22.33 passed the same playback, render and reopen checks.

## The Audio Unit in a named host

From the "Named host" column of the status page's Audio Unit row, after
the 1.5.0 result (1.4.99's moved 28 December 2026, 1.4.71's 26 December 2026, 1.4.53's 24 December 2026, 1.4.31's 21 December 2026, 1.4.14's 20 December 2026, 1.3.22's 19 December 2026, 1.2.19's 13 December 2026, 1.2.7's 12 December
2026, 1.0.0's 10 December 2026):

In GarageBand 10.4.15, the signed 1.4.99, installed for the user only, opened its window whole at 560 × 640 although REAPER had left it nearly full-screen (AU-28), played the 44.1 kHz echo from the installed examples, and none when bypassed, in the Mac's output, the window showing Loaded, refused a copy chosen in Downloads with its cause and the advice to copy it into Music while the installed example played on (AU-22), took Return and Escape in the Gain box (PLUG-115), and saved and reopened a project holding the Reservoir example; its Intel package played the echo at 48 kHz in REAPER 7.86 under Rosetta and passed `auval` there ([record](../reviews/2026-12-26-release-evidence-1.4.99.md#host-smoke-test)).

In GarageBand 10.4.15, the signed 1.4.71, installed for the user only, opened its window whole at 560 × 640 with no remembered size, played the 44.1 kHz echo from the installed examples, and none when bypassed, in the Mac's output, the window showing Loaded, refused a copy chosen in Downloads with its cause and the advice to copy it into Music while the installed example played on (AU-22), and saved and reopened a project holding the Reservoir example; at a size last given it in REAPER the window ran off the screen, and GarageBand cannot resize it (a known limitation of 1.4.71); its Intel package played the echo at 48 kHz in REAPER 7.86 under Rosetta and passed `auval` there ([record](../reviews/2026-12-24-release-evidence-1.4.71.md#host-smoke-test)).

In GarageBand 10.4.15, the signed 1.4.53, installed for the user only, played the 44.1 kHz echo from the installed examples, and none when bypassed, in exports and on the meter, the window showing Loaded, refused a copy chosen in Downloads with its cause and the advice to copy it into Music while the installed example played on (AU-22), and saved and reopened a project holding the Reservoir example, its exports before and after identical; its Intel package played the echo at 48 kHz in REAPER 7.86 under Rosetta and passed `auval` there ([record](../reviews/2026-12-21-release-evidence-1.4.53.md#host-smoke-test)).

In GarageBand 10.4.15, the signed 1.4.31, installed for the user only, played the 44.1 kHz echo from the installed examples, and none when bypassed, in a capture of the Mac's output, refused a copy chosen in Downloads with its cause and the advice to copy it into Music while the installed example played on (AU-22), and saved and reopened a project holding the Reservoir example; its Intel package played the echo at 48 kHz in REAPER 7.86 under Rosetta and passed `auval` there ([record](../reviews/2026-12-20-release-evidence-1.4.31.md#host-smoke-test)).

In GarageBand 10.4.15, the signed 1.4.14, installed for the user only, played the 44.1 kHz echo from the installed examples, and none when bypassed, in a capture of the Mac's output, refused a copy chosen in Downloads with its cause and the advice to copy it into Music while the echo played on (AU-22), and saved and reopened a project holding the Reservoir example from the shared Try an Example filters; its Intel package played the echo at 48 kHz in REAPER 7.86 under Rosetta and passed `auval` there ([record](../reviews/2026-12-19-release-evidence-1.4.14.md#host-smoke-test)).

In GarageBand 10.4.15, the signed 1.3.22, installed for the user only, played the 44.1 kHz echo from the installed examples, and none when bypassed, in a capture of the Mac's output, refused a copy chosen in Downloads with its cause and the advice to copy it into Music while the echo played on (AU-22), and saved and reopened a project holding the Reservoir example; its Intel package played the echo at 48 kHz in REAPER 7.86 under Rosetta and passed `auval` there ([record](../reviews/2026-12-13-release-evidence-1.3.22.md#host-smoke-test)).

In GarageBand 10.4.15, the signed 1.2.19 played the 44.1 kHz echo from the installed examples, and none when bypassed, in a capture of the Mac's output, and refused a copy chosen in Downloads with the advice to copy it into Music while the echo played on (AU-22); its Intel package played the echo at 48 kHz in REAPER 7.86 under Rosetta and passed `auval` there ([record](../reviews/2026-12-12-release-evidence-1.2.19.md#host-smoke-test)).

In GarageBand 10.4.15, the signed 1.2.7 exported the 44.1 kHz echo, and none when bypassed, from a copy of the example outside Downloads, having refused it chosen in Downloads (AU-22), and its Intel package played the echo at 48 kHz in REAPER 7.86 under Rosetta and passed `auval` there ([record](../reviews/2026-12-10-release-evidence-1.2.7.md#host-smoke-test)).

In GarageBand 10.4.15, the signed 1.0.0 exported the 44.1 kHz echo, and none when bypassed, and its Intel package did the same at 48 kHz in REAPER 7.86 under Rosetta ([record](../reviews/2026-12-06-release-evidence-1.0.0.md#host-smoke-test)).

An unsigned 0.23.0 build exported the echo, and none when bypassed, and
`auval` passed it on both architectures; the signed 0.22.87's and 0.22.79's
windows stayed responsive, their Gain, Mix and Latency matched GarageBand's
own controls both ways and their exports held the echo, as 0.22.68's window
and controls did ([check
5](../../project/status.md#checks-left-before-publication)); exports were
aligned at Latency 0 and 1024 on the 0.18.10 source build ([check
8](../../project/status.md#checks-left-before-publication)). Earlier [window
and preset tests](../reviews/2026-11-08-au4-garageband.md) used GarageBand
10.4.14.

## Signed Mac candidates

From the status page's section on the independent walkthrough:

The first approved [signed Mac candidate](../../develop/releasing.md#sign-a-macos-candidate)
passed on 28 November 2026: run 46194402890, from `main` at `ae36bc29`,
signed, notarized and stapled the Apple silicon and Intel downloads, and
its separate verification jobs passed on both. jrp then checked its files
on his Mac: every `SHA256SUMS` entry matched, Gatekeeper accepted both
installers as notarized Developer ID, the installers and the four AU and
VST3 bundles passed the stapled-ticket check, and the ZIPs' plug-ins and
tools passed strict signature verification.

On 29 November 2026, the [v0.22.27 candidate run](https://github.com/jrp2014/convolver/actions/runs/46306652260)
signed and notarized the Mac installers and the plug-ins and tools in the ZIPs
from commit `79591d33`. Separate [Apple silicon](https://github.com/jrp2014/convolver/actions/runs/46306652260/job/141491223050)
and [Intel](https://github.com/jrp2014/convolver/actions/runs/46306652260/job/141491223087)
jobs verified the signed downloads and exercised each installer.

## Check 2: REAPER render, save and reopen

From the "Latest result" column of check 2, after the 1.5.0 result (1.4.99's moved 28 December 2026, 1.4.71's 26 December 2026, 1.4.53's 24 December 2026, 1.4.31's 21 December 2026, 1.4.14's 20 December 2026, 1.3.22's 19 December 2026, 1.2.19's 13 December 2026, 1.2.7's 12 December 2026, 1.0.0's
10 December 2026). Step 9 is the wrong host rate.

With the signed 1.4.99 installers, 26 December 2026 ([record](../reviews/2026-12-26-release-evidence-1.4.99.md#host-smoke-test)): `reaper_check.py` passed at 48 kHz natively three times, the first while `auval` ran in another process, and with the Intel VST3 under Rosetta, every render within −135.52 dB of `expected.wav`; after the upgrade, a project saved with the published 1.4.71 reopened at −3 dB with its echo; with the audible list, the wrong host rate (44.1 kHz) showed Mismatch and silence, naming the usable rates first, and recovered at 48 kHz without choosing the list again, and a refused 44.1 kHz file left the list playing; a project holding Reservoir saved and reopened.

With the signed 1.4.71 installers, 24 December 2026 ([record](../reviews/2026-12-24-release-evidence-1.4.71.md#host-smoke-test)): `reaper_check.py` passed 8 of 8 at 48 kHz natively while `auval` ran in another process, and with the Intel VST3 under Rosetta, every render within −135.52 dB of `expected.wav`; after the upgrade, a project saved with the published 1.4.53 reopened at −3 dB with its echo; with the audible list, the wrong host rate (44.1 kHz) showed Mismatch and silence, naming the usable rates first, and recovered at 48 kHz without choosing the list again, and a refused 44.1 kHz file left the list playing; a project holding Reservoir saved and reopened.

With the signed 1.4.53 installers, 21 December 2026 ([record](../reviews/2026-12-21-release-evidence-1.4.53.md#host-smoke-test)): `reaper_check.py` passed 8 of 8 at 48 kHz natively three times, the first while `auval` ran in another process, and with the Intel VST3 under Rosetta, every render within −135.52 dB of `expected.wav`; after the upgrade, a project saved with the published 1.4.31 reopened at −3 dB with its echo; with the audible list, the wrong host rate (44.1 kHz) showed Mismatch and silence, naming the usable rates first, and recovered at 48 kHz without choosing the list again, and a refused 44.1 kHz file left the list playing; a project holding Reservoir saved and reopened.

With the signed 1.4.31 installers, 20 December 2026 ([record](../reviews/2026-12-20-release-evidence-1.4.31.md#host-smoke-test)): `reaper_check.py` passed 8 of 8 at 48 kHz natively three times, the first while `auval` ran in another process, and with the Intel VST3 under Rosetta, every render within −135.52 dB of `expected.wav`; after the upgrade, a project saved with the published 1.4.14 reopened at −3 dB with its echo; with the audible list, the wrong host rate (44.1 kHz) showed Mismatch and silence and recovered at 48 kHz without choosing the list again, and a refused 44.1 kHz file left the list playing; a project holding Reservoir saved and reopened.

With the signed 1.4.14 installers, 18 and 19 December 2026 ([record](../reviews/2026-12-19-release-evidence-1.4.14.md#host-smoke-test)): `reaper_check.py` passed 8 of 8 at 48 kHz natively three times, the first while `auval` ran in another process, and with the Intel VST3 under Rosetta; after the upgrade, a project saved with the published 1.3.32 reopened at −3 dB with its echo; with the audible list, the wrong host rate (44.1 kHz) showed Mismatch and silence and recovered at 48 kHz without choosing the list again, and a refused 44.1 kHz file left the list playing; a project holding Reservoir from the shared Try an Example filters saved and reopened.

With the signed 1.3.22 installers, 13 December 2026 ([record](../reviews/2026-12-13-release-evidence-1.3.22.md#host-smoke-test)): `reaper_check.py` passed 8 of 8 at 48 kHz natively three times and with the Intel VST3 under Rosetta; a project saved with 1.2.19 reopened at −3 dB with its echo; with the audible list, the wrong host rate (44.1 kHz) showed Mismatch and silence and recovered at 48 kHz without choosing the list again, and a refused 44.1 kHz file left the list playing; a project holding Reservoir saved and reopened (PLUG-45).

With the signed 1.2.19 installers, 12 December 2026 ([record](../reviews/2026-12-12-release-evidence-1.2.19.md#host-smoke-test)): `reaper_check.py` passed 8 of 8 at 48 kHz natively three times, the first while `auval` ran in another process, and with the Intel VST3 under Rosetta, every render within −135.52 dB of `expected.wav`; a project saved with 1.2.7 reopened at −3 dB with its echo; with the audible list, the wrong host rate (44.1 kHz) showed Mismatch and silence and recovered at 48 kHz, and a refused 44.1 kHz file left the list playing.

With the signed 1.2.7 installers, 10 December 2026 ([record](../reviews/2026-12-10-release-evidence-1.2.7.md#host-smoke-test)): `reaper_check.py` passed 8 of 8 at 48 kHz natively three times, the first while `auval` ran in another process, and with the Intel VST3 under Rosetta, every render within −135.52 dB of `expected.wav`; a project saved with 1.0.0 reopened at −3 dB with its echo; with the audible list, the wrong host rate (44.1 kHz) showed Mismatch and silence and recovered at 48 kHz, and a refused 44.1 kHz file left the list playing.

With the signed 1.0.0 installers, 6 December 2026 ([record](../reviews/2026-12-06-release-evidence-1.0.0.md#host-smoke-test)): `reaper_check.py` passed 8 of 8 at 48 kHz with the Intel VST3 under Rosetta, and natively 7 of 8 on its first run, the render after reopening silent although Status showed the filter loaded (ROBUST-16), then 8 of 8 three times (within −135.52 dB of `expected.wav`); a project saved with 0.23.2 reopened at −3 dB and rendered with a largest difference of 0 from 0.23.2's render, also after Bypass was switched off and on during playback; the refused preset and the wrong host rate not run.

With an unsigned 0.23.0 build and a local build of 0.23.2's source, 6
December 2026 ([record](../reviews/2026-12-06-smoke-0.23.md)):
`reaper_check.py`'s render, save, reopen and render passed 8 of 8 at 48 kHz,
natively and with the Intel VST3 under Rosetta (within −135.52 dB of the
example's `expected.wav`); a project saved with 0.22.87 reopened at its
saved −3 dB; the refused preset and the wrong host rate not run. With the
signed 0.22.87 candidate, 5 December 2026
([record](../reviews/2026-12-05-smoke-0.22.87.md)): a project saved with
0.22.79 reopened at its saved −3 dB with the stereo echo; choosing a 44.1
kHz preset while the 48 kHz echo played was refused with no dropout in a
live recording, the window and the log agreeing on cause and fix; an empty
WAV as a first load stayed silent after saving and reopening (all 1,008,000
frames), with the recovery message, until the echo preset restored the
audio; the mono repeat came at 250 ms; Gain, Mix and bypass changed the
rendered levels; a live change to 44.1 kHz showed Mismatch and the return to
48 kHz Active, without a reload; measured, not listened to. With the signed
0.22.79 candidate, installed over 0.22.68 from its installer, 4 December
2026 ([record](../reviews/2026-12-04-smoke-0.22.79.md)): at 48 kHz the
stereo repeat's quieter same-side tap came at 250 ms and the stereo echo's
three repeats at 300 ms intervals, each half the last; the mono repeat
passed; Gain, Mix and bypass changed the measured levels; after quitting and
reopening, and after refusing a 44.1 kHz preset during playback, every
rendered frame matched, and the log explained the refusal and its remedy;
measured, not listened to; the wrong host rate not run. With the signed
0.22.68 candidate installed from its installer, 2 December 2026
([record](../reviews/2026-12-02-smoke-0.22.68.md)): the stereo echo and
repeat renders and the mono repeat render held exactly the expected echoes;
the reopened project and the refused 44.1 kHz preset each kept the echo
sample for sample, and the log explained the refusal; measured, not listened
to; the wrong host rate not run. With the signed Apple silicon VST3 from
both v0.22.27 and v0.22.33, REAPER 7.86 passed all eight stereo playback,
render and project-reopen checks. Identity, echo and repeat renders matched
the packaged CLI. At 48 kHz, choosing a 44.1 kHz preset during playback
showed `Load failed`; the log explained the mismatch and the render
confirmed the previous filter kept playing. On a build of the v0.18.10 tag,
22 November 2026 ([record](../reviews/2026-11-22-live-session-0.18.10.md)):
the render, save and reopen passed (HOST-11's run); the refused preset was
refused and kept playing, but the shown Latency changed to 0 (PLUG-48, fixed
after); the wrong host rate not reported. The live rate change passed on
0.22.87 (above); step 9 as written, after a refused preset, where Status
shows Load failed rather than Mismatch, has not been run since. v0.12.8:
passed

## Check 5: GarageBand

From the "Latest result" column of check 5, after the 1.5.0 result (1.4.99's moved 28 December 2026, 1.4.71's 26 December 2026, 1.4.53's 24 December 2026, 1.4.31's 21 December 2026, 1.4.14's 20 December 2026, 1.3.22's 19 December 2026, 1.2.19's 13 December 2026, 1.2.7's 12 December 2026, 1.0.0's
10 December 2026):

On the signed 1.4.99 installer, installed for the user only, 26 December 2026 ([record](../reviews/2026-12-26-release-evidence-1.4.99.md#host-smoke-test)): a fresh window read "No filter loaded", and its Details 1.4.99; it opened whole at 560 × 640 although REAPER had left it nearly full-screen (AU-28), also after GarageBand restarted; with the 44.1 kHz echo from the installed examples, the Mac's output held three fading repeats, and none with the header's bypass, the window's badge reading Loaded; a copy chosen in Downloads was refused, Could not load naming the copy and Still playing the installed example, the red box giving the cause and the advice to copy it into Music, and the echo played on (AU-22); Return and Escape worked in the Gain box, and a value typed there was applied when the window closed (PLUG-115); a project holding Reservoir saved in about 1.2 s and reopened from a cold start in about 4.3 s; listening, Latency, the recent files and VoiceOver not checked.

On the signed 1.4.71 installer, installed for the user only, 24 December 2026 ([record](../reviews/2026-12-24-release-evidence-1.4.71.md#host-smoke-test)): a fresh window read "No filter loaded", and its Details 1.4.71; with no remembered size it opened whole at 560 × 640, but at the 1469 × 982 points last given it in REAPER it ran off a 1728 × 1117 screen, and GarageBand cannot resize it (a known limitation of 1.4.71); with the 44.1 kHz echo from the installed examples, the Mac's output held three fading repeats, and none with the header's bypass, the window's badge reading Loaded; a copy chosen in Downloads was refused, Could not load naming the copy and Still playing the installed example, the red box giving the cause and the advice to copy it into Music, and the echo played on (AU-22); a project holding Reservoir saved in about 0.8 s and reopened in about 1.1 s with GarageBand running; listening, Latency and the recent files not checked.

On the signed 1.4.53 installer, installed for the user only, 21 December 2026 ([record](../reviews/2026-12-21-release-evidence-1.4.53.md#host-smoke-test)): a fresh window read "No filter loaded", and its Details 1.4.53; with the 44.1 kHz echo from the installed examples, exports and the meter held three fading repeats, and none with the header's bypass, the window's badge reading Loaded throughout; a copy chosen in Downloads was refused, Could not load naming the copy and Still playing the installed example, the red box giving the cause and the advice to copy it into Music, and the echo played on, its export identical to the one before (AU-22); a project holding Reservoir saved in about 0.8 s and reopened from a cold start in about 2 s, its complete exports before and after identical; listening, Latency and the recent files not checked.

On the signed 1.4.31 installer, installed for the user only, 20 December 2026 ([record](../reviews/2026-12-20-release-evidence-1.4.31.md#host-smoke-test)): a fresh window read "No filter loaded", and its Details 1.4.31; with the 44.1 kHz echo from the installed examples, a recording of the Mac's output held three fading repeats, and none with the header's bypass, although the window's badge stayed Active; a copy chosen in Downloads was refused, Could not load naming the copy and Still playing the installed example, the red box giving the cause and the advice to copy it into Music, and the echo played on (AU-22); a project holding Reservoir saved in about 0.8 s and reopened from a cold start in about 1 s; listening, Latency and the recent files not checked.

On the signed 1.4.14 installer, installed for the user only, 19 December 2026 ([record](../reviews/2026-12-19-release-evidence-1.4.14.md#host-smoke-test)): a fresh window read 1.4.14 and "No filter loaded"; with the 44.1 kHz echo from the installed examples, a recording of the Mac's output held three fading repeats, and none with the header's bypass; a copy chosen in Downloads was refused, the red box giving the cause and the advice to copy it into Music, and the echo played on (AU-22); a project holding Reservoir from the shared Try an Example filters saved in about 1 s and reopened from a cold start in about 2.5 s; listening, Latency and the recent files not checked.

On the signed 1.3.22 installer, installed for the user only (HOST-19), 13 December 2026 ([record](../reviews/2026-12-13-release-evidence-1.3.22.md#host-smoke-test)): a fresh window read 1.3.22 and "No filter loaded"; with the 44.1 kHz echo from the installed examples, a capture of the Mac's output held three fading repeats, and none with the header's bypass; a copy chosen in Downloads was refused, the red box giving the cause and the advice to copy it into Music, and the echo played on (AU-22); a project holding Reservoir saved in about 0.8 s and reopened from a cold start in about 2.5 s (PLUG-45); listening, Latency and the recent files not checked.

On the signed 1.2.19 installer, 12 December 2026 ([record](../reviews/2026-12-12-release-evidence-1.2.19.md#host-smoke-test)): a fresh window read 1.2.19 and "No filter loaded"; with the 44.1 kHz echo from the installed examples, a capture of the Mac's output held repeats at 0.3, 0.6 and 0.9 s, each half the one before, and none with the header's bypass; a copy chosen in Downloads was refused with the advice to copy it into Music, and the echo played on (AU-22); listening, Latency, save and reopen and the recent files not checked.

On the signed 1.2.7 installer, 10 December 2026 ([record](../reviews/2026-12-10-release-evidence-1.2.7.md#host-smoke-test)): a fresh window read 1.2.7 and "No filter loaded"; the 44.1 kHz echo chosen in the window from a folder in Downloads was refused ("cannot read this file", AU-22), and a byte-identical copy in `/private/tmp` loaded: exports held repeats at 0.3, 0.6 and 0.9 s on both channels, each half the one before, and none with the header's bypass; listening, Latency, save and reopen and the recent files not checked.

On the signed 1.0.0 installer, 6 December 2026 ([record](../reviews/2026-12-06-release-evidence-1.0.0.md#host-smoke-test)): a fresh window read 1.0.0 and "No filter loaded"; with the 44.1 kHz echo chosen in the window, exports held repeats at 0.3, 0.6 and 0.9 s on both channels, each half the one before, and none with the header's bypass; one System Overload alert while another host was starting, none in 14 s of bypassed playback alone; listening, Latency, save and reopen and the recent files not checked.

On an unsigned 0.23.0 build and a local build of 0.23.2's source, 6 December
2026 ([record](../reviews/2026-12-06-smoke-0.23.md)): exports held three
echoes 0.3 s apart, each about half the last, and none with the header's
bypass; GarageBand's own preset set the Mix box back from 42 to 100;
listening, Latency and the recent files not checked. On the signed 0.22.87
candidate, 5 December 2026
([record](../reviews/2026-12-05-smoke-0.22.87.md)): the window responded
after 33 s idle; Gain, Mix and Latency agreed both ways between the window
and GarageBand's controls; the wet export held three echoes 300 ms apart and
the bypassed one only the dry click; listening and the update interval not
established (the two views were opened separately). On the signed 0.22.79
candidate, 4 December 2026
([record](../reviews/2026-12-04-smoke-0.22.79.md)): the window responded
after 31 s idle; Gain, Mix and Latency matched both ways between the window
and GarageBand's controls; bypass toggled during playback, and exports held
all three echoes on both channels, and none when bypassed; listening and the
update interval not established (the two views were opened separately). On
the signed 0.22.68 candidate, 2 December 2026
([record](../reviews/2026-12-02-smoke-0.22.68.md)): the window stayed
responsive after 36 s idle, and Gain, Mix and Latency changes in the window
and in GarageBand's own controls each showed in the other; listening, bypass
by ear and the update interval not established.

## Responsiveness qualification

From the status page's performance notes, between REL-6's qualification
of the 0.12.5 source and the run on the 0.22.68 source that later
releases reused:

On 29 November 2026 all 24 cold and warm VST3 and Audio Unit cases passed on
the 0.22.27 source (Apple M5 Max, 128 GB, macOS 27.2.1). The longest
measured host-thread hold was 52.2 ms. The machine reported battery power,
outside the formal mains-power conditions. On 30 November the same Mac ran
all 24 cases on the 0.22.33 source on mains power. All passed, with a
longest host-thread hold of 58.3 ms.
