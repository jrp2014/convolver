<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Plug-in tests

[Documentation index](../README.md) · [Tests](testing.md) · [Plug-in adapter contract](plugin-contract.md)

For contributors changing a plug-in adapter: what the plug-in tests
establish and their limits. [Host compatibility](../project/host-compatibility.md)
lists tested versions, failures and retests. The native tests, the historical tests,
fuzzing and the release checks are in [tests and their boundaries](testing.md);
when CI runs which of them is in [CI](ci.md).

**In short:**

- The PLUG-2 harness runs every format on the same filters and compares
  each with the command-line tool; the lifecycle sequences drive each
  adapter through the host calls that restore, replace and stop it.
- Each format also has its own tests, validators (pluginval, `auval`,
  `lv2lint`) and headless hosts (lilv, AVAudioEngine, Ardour, Pedalboard). None of them proves
  a named commercial host works; that is [host testing](host-testing.md).

Contents: [plug-in comparisons](#plug-in-comparisons) ·
[lifecycle sequences](#lifecycle-sequences-plug-7) ·
[load timing](#load-timing-perf-9) ·
[plug-in format tests](#plug-in-format-tests): [VST3](#vst3-tests),
[pluginval](#pluginval), [Pedalboard](#pedalboard), [Audio Unit](#audio-unit-tests),
[AVAudioEngine render](#avaudioengine-render), [LV2](#lv2-tests),
[Ardour, headless](#ardour-headless), [Jalv, headless](#jalv-headless),
[Carla, headless](#carla-headless)

<a id="plug-in-comparisons-plug-2"></a>

## Plug-in comparisons

Every plug-in adapter is held to the same rules by one harness,
[`tests/plugins/harness.hpp`](../../tests/plugins/harness.hpp). Each format's test
implements its small `Adapter` interface by driving the format's own host API
(VST3 in [`tests/vst3/harness_tests.cpp`](../../tests/vst3/harness_tests.cpp), LV2 hosted
by lilv in [`tests/lv2/harness_tests.cpp`](../../tests/lv2/harness_tests.cpp));
the harness owns the cases and the criteria.

**Fixtures.** The [first-use examples](../../examples/first-use/README.md) are the
shared fixtures: a mono IR file, a stereo `.cfg` with cross-feed, a fractional
route gain and an output delay, and a 2→6 crossover with level trims and
delays. Every route has a different response, so a swapped channel fails.
[`tests/plugins/fixtures.py`](../../tests/plugins/fixtures.py) writes them from
integer arithmetic and a seeded generator, and holds the Python WAV, noise and
oracle helpers that the pluginval acceptance test and the release example
generator also use.

- `examples.fixtures`: the committed fixtures are byte for byte what the
  generator writes. After changing the generator, regenerate them with
  `python3 tests/plugins/fixtures.py write examples/first-use`.
- `examples.first_use`: runs the commands marked `<!-- first-use-example -->` in
  the README, the examples README and
  [your first filter](../use/first-filter.md) exactly as written, with the CLI just
  built, and compares every render with the `expected.wav` (the oracle)
  beside its input within 1e-5. Every fixture must have a documented render;
  the `formats` list (EDGE-1) one with the stereo, crossover and its own
  96 kHz input, each giving that fixture's output. It then renders the three
  filters again with `--block-size 0`, the plug-ins' default Latency 0, and
  leaves those in `BUILD/first-use/` as the CLI reference for the adapters: a
  render without `--block-size` uses a larger internal block, which rounds
  differently (PERF-76).

**Two references.** The independent double-precision oracle
([`tests/native/oracle.hpp`](../../tests/native/oracle.hpp), shared with
`native.engine`) is the authority: at most 1e-5 absolute. The CLI render shows
that the adapter is wired to the engine as the CLI is: a fresh instance must
reproduce it exactly, sample for sample, once the 256-frame latency is allowed
for. Both run the same engine, so the CLI alone could hide a shared defect.
A fresh instance is the only one living in the test, so it is unstaggered
([data flow](architecture.md#processing-data-flow), step 8); a check that
compares two instances living at the same time allows float rounding,
PLUG-2's 1e-5.

**Cases**, for each fixture (case names as printed, for example
`bypass[crossover]`):

| Case | Requirement |
| --- | --- |
| `initial` | A filter loaded before activation: latency exactly 256, the exact tail, oracle and CLI agreement from the first frame; blocks of 1, 61, 300 and the host maximum (1024), each with separate and shared (in-place) buffers, and a variable block pattern |
| `restore-after-activation` | A filter loaded after activation but before audio is installed directly, without a crossfade |
| `restore-before-setup` | State restored before the host negotiates rate and layout (VST3, AU) is installed directly at activation; skipped for formats that always know their configuration first (LV2) |
| `restore-before-setup-mismatch` | Well-formed state for another rate, restored before setup, is kept as the saved state; activation plays exact silence; correcting the rate brings the filter back |
| `live-replacement` | The old filter plays on for the latency and the new filter's tail, then a 5.33 ms linear crossfade (256 frames at 48 kHz, the fixtures' rate), after which the new filter plays as if it had always played; two loads before the next callback, and a third during the wait, coalesce to the newest |
| `tail-after-replacement` | Replacing long with short keeps reporting the long tail; reactivation reports the short tail exactly and plays the short filter afresh; replacing short with long raises it again |
| `same-filter-restore` | During playback, state holding the filter already playing (made 2000 frames longer, so the tail outlasts the crossfade) is restored after the input stops: the tail rings on as if nothing arrived, at the same latency ([scope of each change](plugin-contract.md#scope-of-each-change)); after a reset, the same filter arriving again plays silence. A known deviation in every format from 12 to 13 November 2026, until PLUG-38 |
| `same-filter-new-latency` | During playback, state holding the filter already playing (lengthened as above) with Latency 256 and Gain −6 dB builds a new processor, as the Latency row of the [scope of each change](plugin-contract.md#scope-of-each-change) says: the host is told 256 frames at once, the tail is the filter's, and from the next frame the filter plays at the new latency and the state's Gain with fresh history, nothing of the earlier audio or its tail (PLUG-39 step 0). Skipped where the harness cannot restore settings with a filter: the Audio Unit's are parameters in its ClassInfo's data entry (`au.adapter`'s `latency_parameter` checks the reported latency and the delay for this case, and `restore_latency_prepared_once` a different filter with a new Latency), and LV2's host sets its ports |
| `failed-replacement` | A filter with more inputs than the format takes is rejected while active; the running filter plays on uninterrupted and stays the saved state. A wrong-rate filter is then kept instead (PLUG-84): it becomes the saved state and plays exact silence |
| `failed-replacement-inactive` | The same while inactive: rejected at once, and reactivation plays the last valid filter; a wrong-rate filter is then kept, and the next activation plays exact silence |
| `failed-initial-load` | A first filter that cannot be used (more inputs than the format takes) is rejected, nothing is saved, and the instance plays exact silence, never its input; a valid filter loads afterwards. A wrong-rate first filter is kept instead (PLUG-42, PLUG-84: restored state is always kept), saved as the filter, and plays the same silence |
| `empty-instance` | Nothing loaded: identity for equal counts, exact silence for unequal counts |
| `bypass` | A 1.33 ms ramp (64 frames at 48 kHz) to the input delayed by 256 frames (input *c* to output *c*), and back. With unequal counts the ramp goes to silence on every output instead |
| `bypass-crossed` | The fixture with every output fed from the next one's input (PLUG-130): the same ramp goes to silence. Skipped for the mono and crossover fixtures, whose channels cannot be crossed |
| `reset` | Exact silence after a reset, then the filter plays as if fresh |
| `silence-flags` | Input flagged silent does not cut the tail short; outputs flagged silent are silent |
| `nonfinite-input` | NaN and infinite input samples count as silence; output stays finite |

Every render of a filter continues 512 frames past the end of its tail, where
the output must be within tolerance of zero.

These follow the [shared adapter contract](plugin-contract.md).
A format that does not yet meet part of it lists those cases as **known
deviations**, each with the text its failure must contain and the TODO item
that fixes it. The run prints them and still passes, but a listed case that
fails in any other way, or starts passing, fails the run, so the list can
neither hide a new defect nor go stale. A listed case stops at its first
failure, so its later checks run only once it is fixed. No format lists
any now: PLUG-38 removed the last, `same-filter-restore` for each format's
three fixtures (listed from 12 to 13 November 2026), and VST3's earlier 13
were removed by [VST3-7](../../TODO.md#done). Its driver
counts an instance as configured once it has been activated with the setup,
because a VST3 host commits to its rate and buses at activation (JUCE-based
hosts call `setupProcessing` with placeholder values before restoring state).
The harness prints the worst error against the oracle; 1.8e-7 with Ooura on
Linux on 22 October 2026.

LV2 lists none either. Its two restore-before-setup cases are skipped (LV2
knows its rate and channels from instantiation), and the tail checks are
skipped because LV2 core cannot report a tail: its driver's
`Adapter::reports_tail()` returns false, and every other check of those cases,
the audio included, still runs. LV2 has no separate reset, so the driver's
reset is deactivate and activate, and it reads the latency port after a
zero-frame `run()`, as hosts do before audio. [LV2 tests](#lv2-tests)
lists its other tests.

`au.harness` (macOS, `CONVOLVER_BUILD_AU=ON`) drives the Audio Unit through the
Audio Unit API with the unit registered in the test process; it loads filters
as `.aupreset` dictionaries, converts latency and tail from seconds, and lists
no known deviations.

`vst3.harness`, `lv2.harness` and `au.harness` need their plug-in builds, the
CLI and the native targets; CTest runs `examples.first_use` first. A new format adds a driver beside its other tests
and a CTest entry with `FIXTURES_REQUIRED first_use_renders`, as in
[`plugins/vst3/CMakeLists.txt`](../../plugins/vst3/CMakeLists.txt). Status ports
and host error messages are format-specific; LV2 and AU check them in their
own tests.

## Lifecycle sequences (PLUG-7)

A host does many things to an instance in turn: it loads filters, plays,
resets, bypasses, stops and starts it, changes the rate or the channels, saves
and reopens the session. Each is tested on its own above; the defects found in
jrp's reviews of 0.4.19 and 0.4.30 came from combinations. The runner in
[`tests/plugins/lifecycle.hpp`](../../tests/plugins/lifecycle.hpp) holds a small
reference model of the [shared adapter contract](plugin-contract.md): plain
data and one function per operation, each rule citing the contract clause or
the format's specification it comes from, never the implementation.

**Sequences.** Each format's driver says which operations it supports. The
runner enumerates every allowed sequence up to a length after each start:
a negotiated empty instance, one already playing filter A, and one created
before the host negotiated anything (LV2, which fixes the rate and channels at
instantiation, starts instead with filter A's file queued for the worker).
Then it runs fixed sequences (the defects found so far) and eight seeded
sequences of 40 operations. Every
sequence starts on a new instance.

**Checks.** After the last operation of an enumerated sequence, and after every
operation of a fixed or seeded one, it compares with the model:

- the saved filter, the "load failed" flag and (VST3) the saved bypass;
- the failure record: its kind, its request number and whether it is silent;
- LV2's saved filter path and status port;
- the Gain and Latency the instance would save (VST3's state, the Audio
  Unit's parameters) and the latency it reports to the host, which is the
  one that plays, or the chosen one while inactive (PLUG-39 step 0);
- what is audible. A burst of noise must come out as the double-precision
  oracle of the filter the model says plays, at the model's Gain and
  Latency, or as the dry input delayed by the latency, or as exact silence.
  After a new Latency while active the model does not describe the new
  processor's first frames, so it listens once they have settled. With no
  audio since the last activation or reset, the filter must play from the
  first frame (direct installation); otherwise silence is played first until
  every ramp and crossfade is over. Every prefix of an enumerated sequence is
  enumerated too, so this covers the audible filter after every operation
  without listening in between, which would change the sequence;
- that no audio-thread call allocates, frees or locks: each callback, and since PLUG-39 step 0 also the
  audio-thread calls each operation makes outside them (a VST3 callback
  with only parameter changes, `setProcessing`, LV2's `run()` that
  delivers a chosen file). The guard counts `operator new` and `delete`
  (aligned forms included) and, on Linux, `pthread_mutex_lock`.
  [`tests/plugins/audio_guard.hpp`](../../tests/plugins/audio_guard.hpp)
  replaces them in the test executable and checks at start that it sees
  allocations and locks, including the LV2 plug-in library's own (linked
  with `ENABLE_EXPORTS`). It does not see `malloc`, `fftwf_malloc`, try-locks
  or read-write locks. Under AddressSanitizer on macOS, which interposes
  `operator new` for every library, it cannot see the LV2 plug-in's
  allocations: `lv2.lifecycle` then runs its sequences with those checks
  off and without the out-of-memory restores below, which the guard brings
  about, and says so; and the LV2 tests keep the plug-in's library loaded,
  since unloading and loading it again fails under that sanitizer there
  (LV2-13). Linux CI's sanitizer builds check them.

**Running out of memory.** As `native.host` does for `HostFilter` alone
(`allocation_failures`), fixed sequences load filter B with the plug-in's
allocations failing from the first onwards, then from the second, and so on
until it loads (`state-B-starved`), and again with only one allocation failing
each time (`state-B-shortage`). After each failed attempt the saved filter
must be unchanged and, while active, what plays must still be what the model
expects. `state-malformed-starved` (ROBUST-3) restores malformed state with
the allocations failing from each one in turn until the failure is recorded:
an empty active instance must play silence from the attempt that records it,
which caught LV2 playing the input and VST3 letting an exception escape when
memory ran out just after the record. Only allocations made during the plug-in's own call fail: for Audio
Units that call goes through the Audio Unit SDK's dispatch, whose C++
allocations fail too, while Core Foundation's never do (they do not go
through `operator new`).
These are fixed sequences only, at the start of a session, as a replacement,
while inactive and before the host is configured, because each one restores
the state some fifty times.

**Settings.** `gain` toggles Gain between 0 and −6 dB while active, as host
automation does; `latency` toggles Latency between 0 and 64 frames, at any
time; `state-A-settings` restores filter A with Gain −12 dB and Latency 128
frames in the state. Accepted VST3 state sets the settings it holds, or the
defaults when it holds none; in the other formats a restore leaves them as
the host set them, and a reopen brings them back in every format. The host
layer's driver and VST3 take all three operations. LV2 and the Audio Unit
take `gain` only: both apply a new Latency on queues of their own (LV2's
worker, the Audio Unit's Latency queue), which the model does not follow, so
their Latency is covered by `lv2.adapter` (`settings_ports`) and
`au.adapter` (`latency_parameter`, which also restores the playing filter
with another Latency). Output ports are read after one refresh per check,
LV2's two `run()` calls of no frames while active, so that reading the
status and the latency adds no processing to the sequence. VST3's saved
settings are read from the state the check has already saved.

A failure prints the sequence, for example
`start state-A play state-empty file-refused listen`, and the check that
failed; `lifecycle::parse` turns it into a fixed regression.
CTest runs `vst3.lifecycle` and `au.lifecycle` with the
[Convolver log's](../use/plugin-status.md#the-convolver-log) file off, except
on Windows, since writing it took most of their time on macOS (CI-82). To see
the log of a failed sequence, run the test's program yourself with
`CONVOLVER_LOG` set to a file.

| Test | Driver | Operations beyond loading state, playing, bypass, reset, stop, start and reopen |
| --- | --- | --- |
| `native.host_lifecycle` | `HostFilter` and `HostProcessor` with only what the contract asks of an adapter ([`host_lifecycle_tests.cpp`](../../tests/native/host_lifecycle_tests.cpp)) | Rate and layout changes, negotiation after restoring, Gain and Latency |
| `vst3.lifecycle` | The processor through its SDK interfaces ([`lifecycle_tests.cpp`](../../tests/vst3/lifecycle_tests.cpp)) | The same, bypass and the settings saved with the state, and state holding settings |
| `au.lifecycle` | The unit through the Audio Unit API, macOS only ([`lifecycle_tests.cpp`](../../tests/au/lifecycle_tests.cpp)) | Rate and layout changes, negotiation after restoring, and Gain; formats bind once the unit has rendered |
| `lv2.lifecycle` | The plug-in through lilv ([`lifecycle_tests.cpp`](../../tests/lv2/lifecycle_tests.cpp)) | Gain; the empty state map; filter files queued for a worker that runs only when a sequence says, so a request can be outstanding across any other operation, teardown included; a full worker queue; a request overtaking one the worker is preparing; a host with no worker. The audio-thread guard checks that taking a refused reply neither allocates nor locks (ROBUST-30), and each reopened session's log explains a saved failure, and only then |

**Length.** `CONVOLVER_LIFECYCLE_LENGTH` sets how many operations are enumerated
after each start: 4, or 3 in sanitizer builds, where a sequence is ten to
twenty times slower. LV2, with about twice as many operations, uses one fewer
(`CONVOLVER_LV2_LIFECYCLE_LENGTH`), and one fewer again for its 1-in, 1-out
and 2-in, 6-out layouts. Each executable also takes the length as its last
argument. On one machine in October 2026, `vst3.lifecycle` (Debug,
no sanitizers) ran 31,170 sequences per layout (31,152 enumerated, the rest
fixed and seeded), for both layouts in about 30 seconds. Sequences holding a
settings operation (PLUG-39 step 0, November 2026) are enumerated up to
three operations only (`Options::settings_length`), so builds without
sanitizers enumerate them no further than sanitizer builds do. At every
length they made 73,065 sequences per layout, and Windows CI's
`vst3.lifecycle` went from 84 seconds to its 300-second timeout. Limited,
`vst3.lifecycle` runs 33,877 sequences per layout against 31,174 just
before step 0: 10.8 seconds for both layouts in a Release build on the
cloud machine, against 10 seconds. The Intel macOS candidate's Release run
took 124 to 221 seconds in ten passing runs on 20 and 21 November 2026 and
exceeded its 300-second limit on a slow runner, so `vst3.lifecycle` has the
600 seconds `au.lifecycle` and `lv2.lifecycle` have (CI-50).

## Load timing (PERF-9)

`vst3.load_timing`, `au.load_timing` and `lv2.load_timing` (label `timing`)
measure how long each format's load entry points hold the caller's thread
while a filter of 1, 10 or 30 seconds loads, is replaced and is reset, and
whether audio callbacks on another thread finish in time meanwhile. They
judge only optimised builds without sanitizers; elsewhere, or when a quiet
baseline shows the machine was busy, they report "not qualified" and CTest
shows them as skipped, never as passed. Each first runs a bare scheduler
probe, empty callbacks with no plug-in, to tell a busy machine from the
harness, and on macOS the audio thread uses the time-constraint policy a
host's audio thread has (PERF-69). `native.load_timing_harness` tests
the verdict rules without timing. The method, the limits, the verdict rules,
the [audio thread's scheduling](load-timing.md#the-audio-threads-scheduling)
and the JSON records are on [load timing](load-timing.md).

## Plug-in format tests

What each plug-in format's own tests cover, beyond the shared
[comparisons](#plug-in-comparisons). How the plug-ins behave for users
is in [how the plug-ins behave](../use/plugins.md).

### VST3 tests

Tests cover direct numerical results, planar and in-place float and double
buffers, callback sizes crossing partition boundaries, silence and tails,
output silence flags with 32- and 64-bit buffers (set exactly when a call left
a channel all zero, so never during a tail; VST3-10), bypass automation, reset, concurrent replacement, C++ allocation and
deallocation guards, corrupted state, and presets after their source files are
deleted. The SDK validator loads the actual bundle; separate tests call the
real processor and controller SDK interfaces. `vst3.harness` runs the PLUG-2
comparisons; the adapter lists no known deviations (VST3-7 and PLUG-38
removed them).
`vst3.upgrade` restores each preset kept from a published release
(COMPAT-1) in the bundle, loaded from its file as a host loads it, and
compares the render with the audio that release rendered, by the rule
`upgrade.cli` uses; it does the same with the Convolver state in each REAPER
project kept from a release. It runs where `vst3.validator` runs.

The [release walkthrough](host-testing.md#choose-the-run) leaves several
repeatable checks to CI (HOST-28).

- `vst3.adapter` and `au.editor` load the full Reservoir example, save
  its state and restore it in a fresh instance. Both channels must still
  ring after 48 blocks of 512 frames and the rendered samples must match
  exactly. Only the extended host run tests the DAW's own project storage.
- `vst3.adapter` checks silence and the rates offered at a list mismatch,
  recovery at 48 kHz, continued playback and both names after refusing a
  file, and six numbered outputs after restoring the list without its files.
- `au.editor` reopens the editor after switching filters, checks the final
  plot against a flat response, compares five views' Copy Data with a private
  pasteboard and checks the saved size in a new process.
- Windows `vst3.editor` supplies 96, 120, 144 and 192 dpi to the test
  editor and checks the layout, status and tooltip wrap width;
  `usable_everywhere` (TEST-8) checks the usable sizes with the long
  refusal, Bypass and each workspace at 120, 144, 192 and 240 dpi. A real
  monitor move still depends on the host forwarding the change.

In `vst3.adapter`, `bypass_handoff` (DIAG-43) drives a connected controller
and processor. The test host can accept an edit and withhold it from
`process()`, deliver it later or reject it. A half-level impulse with a
quarter-level echo 300 frames later distinguishes filtered from dry audio.
The test compares the samples, saved bypass and Copy Diagnostics, including
a flush without audio, a block-end change, automation and state restore.
On rejection it checks the previous control value, including an edit that
is still queued, and a host update during the call. It also checks refusal
when the host sets no component handler. In `component_state_off_ui_thread`,
the host restores Bypass, Mix or Gain to the same value as an edit it
refuses. The restore must survive, on either thread, with the controller
paired or unpaired. The Windows editor test checks the checkbox, Mix box
and slider after refusal and the Gain
trace after accepted and rejected edits. The adapter also checks Gain
against the impulse amplitude and distinguishes the stored Manual value
from the gain applied in Clip-safe mode. For the
host measurements see [VSTHost](host-testing.md#vsthost-158-on-windows-32-bit).

`vst3.adapter` also checks the settings (VST3-4): the parameters' order,
flags, ranges, value text and `kDryWetMix`, Gain and Mix in the audio,
saving them as host state version 3 (at the defaults too, PLUG-35) and
restoring them in a second instance, an older state resetting them to
their defaults, 0 dB from a host that
keeps normalized values as float, and the Latency (VST3-16): a choice
while active is the one `getLatencySamples()` reports when the host is asked
to restart (the test reads it then, as REAPER does) and delays an impulse by
exactly the chosen frames at once, in both directions, after quick
successive choices and after a restart; a choice whose processor cannot be
built (a test hook) keeps the running latency, is logged and is built at
the next activation, and one made after a load has cleared a fault leaves
Status Active (ROBUST-8, in `status_and_log()`); a choice while inactive waits for the activation; and
a restored state with another Latency plays it at once.
`gain_modes()` (PLUG-10) plays each Gain mode's figure and checks its log
line; with a filter whose bound is +54.2 dB (DIAG-31), Clip-safe plays the
same output as Manual at that gain, and the log says the filter plays far
quieter than music needs.
`bypassed_log_lines()` (PLUG-39 step 4) checks that with bypass on the log
says what bypass plays: a refused replacement, a start, and restored state
saved bypassed and kept until it suits the host.
`latency_while_playing()` changes the Latency 24 times and replaces the
filter 8 times while another thread calls `process()`, waiting for a block
between changes, then checks the last filter at the last Latency; the
sanitizer build reports a use after free if the control side frees a
processor `process()` is still using. `latency_handover_does_not_wait()`
does the same step by step (PLUG-39 step 3): it holds `process()` inside a
block through a test hook while another thread chooses a Latency, and
checks that the choice returns while the block is held, that the new
latency is reported at once, that the old processor is not freed while the
block holds it, even after `setProcessing()`, the other reader, has held and
let go of the new one, or by a later control call
(`freeing_processor_for_tests`, with AddressSanitizer as a second check),
that the next control call frees it, and that the next blocks play the new
processor (an impulse comes out 1024 frames later). And a filter at the
saved-state limit (PLUG-13) that is restored, given Gain −6 dB, saved and
restored in a second instance, with one sample more refused. And the window's messages
(VST3-3): the decoded report, a fresh report on request after a Gain
change, no request for the host to reread the parameters while the
Status line stays the same, no report built for four idle reads, exactly
one for a Gain change from the host, a Latency change from the window in the
next report and none for the read after it (PERF-64), a chosen WAV accepted (the project marked changed, the status
Active, the filter named and saved) or refused for its rate, and an empty
path. PLUG-26's `chosen_preset()`, with a host that offers `setDirty` and one
that does not (Audacity 4.0.2): a chosen `.vstpreset` plays its filter and
its Gain, Mix and Latency, the controller's parameters agree, each changed
setting is reported as one `beginEdit`/`performEdit`/`endEdit` gesture with
one latency restart, the saved state is the preset's, and the values the host
hands back change nothing; choosing it again reports no settings edit (only
VST3-17's Latency edit for a host without `setDirty`); a preset without
settings leaves them; one a processor saved at the default settings resets
them, reporting each as an edit, with a latency restart (PLUG-35); another plug-in's preset, a damaged one, one with no
filter, a missing file and a preset for another rate are refused, changing
neither the filter nor the settings. `chosen_preset_before_activation()`
chooses one before the host activates the plug-in: the settings are stored
and reported, and the first activation plays its Latency. The components also connect
through a forwarding proxy and a deferring one, as a host may connect them
(VST3-15), which only delays pairing (VST3-26): the report, a new Latency
(the host asked to restart only once the processor has it, and three quick
changes each read as it plays) and a chosen file accepted and refused (the
project marked changed only for the accepted one, and the refusal answered
at once). `pairing_follows_connection()` (VST3-27, jrp's review of
`33971caf`) moves one controller from processor A to processor B through
delaying proxies and delivers A's answer late, while the controller is
connected to nothing, before B's answer and after it. A's halves connect
processor first, controller first, or controller first with the request
dropped (A then asks for it again); the controller has either paired with
A, and A's answer is delivered a second time, or not yet received it. In
each of the 18 variants at least one late answer from A arrives, the
controller keeps showing B's Latency, a later choice reaches B, and A saves
what it had. Last, one pair is disconnected and connected again controller
first, with the request dropped: it pairs again.
`pending_choice_follows_connection()` (VST3-28, jrp's review of `777299f3`)
chooses a Latency or a Gain mode while the controller is connected to A but
A's answer is held, then moves the controller to B: B saves and shows its
own setting, and A saves its own too, also once A's held answer arrives. A
choice made before any connection, or while the controller is connected to
nothing, reaches B. Reconnected to A itself, the controller drops the
choice and shows A's Latency. `edits_follow_connection()` (VST3-29, jrp's
review of `main` since `v0.18.16`) does the same with Gain, Mix and Bypass
set by the host: set on A's connection, the controller shows B's value after
pairing; set before any connection or between two, the host's value stays.
`component_state_off_ui_thread()` restores the controller 200 times on
another thread, unpaired and paired, while the UI thread edits, reads and
reports; under ThreadSanitizer nothing races, and the UI thread then shows
the last restore. `restore_elsewhere_before_pairing()` (VST3-29's
independent review) chooses a Latency or sets Gain while the processor's
answer is held, restores the controller on another thread, then delivers
the answer: the processor keeps its restored Latency and the controller
shows the restore. The plug-in reads the files with AudioToolbox on
macOS and libsndfile on Linux and Windows (VST3-12). PLUG-22's
`saved_filter_name()` checks the controller state: its format read back,
and damaged, newer, over-long or empty-field states read as no name; an
instance with no file saving an empty state; a file's name saved,
restored in a second instance in host order (component state, then the
controller's) and shown with no file path, in the Copy Diagnostics text
too, kept when saved again, and dropped for a preset of another filter.
PLUG-53's `preset_name_heading()`: a named preset chosen in the window
heads it with its own name and keeps the filter file's name in the file
line, after reopening and saving again too; a WAV chosen afterwards shows
its own name and saves no preset name; the same preset from the host's
menu (`PresetFile::loadPreset`) shows its name, and an older preset its
file's or "Saved filter (no name)";
and Bypass set through the controller reading Bypassed, then Active, at
once.

On macOS `vst3.editor` opens the window (VST3-11) as a host does:
`createView("editor")` (and nothing for another name), NSView only,
resizable, its size, attached to an off-screen window's content view, the
shared view with VST3's own class name, the status and title, the two
sliders and the Latency menu, a Gain the host set shown in the window, a
reset that is one `beginEdit`, `performEdit`, `endEdit`, a Latency choice
that is one edit, plays at once and asks the host to restart (the row
showing the time it adds), and one whose processor cannot be built (the row
saying it is not in use yet until the next activation), the Bypass checkbox (one
edit per click, and following the host), a chosen WAV loaded and the
project marked changed, the Gain mode menu leading the Gain row (the Gain
slider disabled and its value read-only outside Manual, with the note under the row), the
Choose Filter menu's items with the file under Recent, its Reload (named
for the file), a change to the file reloaded on the second check (not with
Auto-Reload While Window Is Open unticked, and not when the file is gone), Copy Diagnostics, the folded
lines opening with no resize request (PLUG-110: the frame and Gain unmoved, the workspace
scrolling with its scrollbar in sight), and `removed()`. EDGE-2: it resizes the window as a host does
(`checkSizeConstraint`, then `onSize`): sizes too narrow and too short
brought to 560 points and the least height, and 5,000 points taken; at 560
points every note under Gain and Mix and beside Latency whole in its slot;
at 760 points the plot 200 points wider and taller, Plot options still at
the end of the first row, and neither Show Cursor (chosen in Plot
options) nor the focus on the plot moving anything; at the least height the
plot at its least, and Tab bringing each control it reaches into view, twice round
(buttons and menus too where macOS's Keyboard navigation is on; the
workflow runs the test with it on, then off), the same below that height,
where the body scrolls, and a focus no key moved scrolling nothing; a refusal at 560 × 640
with scroll bars beside what is cut short; every frequency label under the
plot at 560; a host's window freed with the
view still in it (`tests/native/freed_window.h`, in the Audio Unit's test
too); at 560, 760,
1,280, 1,920 and 3,440 points (laptop, desktop and ultrawide) the plot as
wide as the window allows, Gain's slider and the Response headline's lines
at a readable width, the slider and its value together, the buttons at
their own size and nothing outside the window; the size remembered for the
next view, and a size the host gives without asking first taken but not
remembered. The Windows test does the same in its own function, with a drag
that changes only the width (the window and the host's frame the same
height after it), the size remembered after the host destroys its window
first, the next window opening at it within the screen's work area, Plot options at the end of the first row at 560 and 760 units, its commands (a smoothing named in the finding, Show Cursor moving nothing, Copy Data's answer beside the cursor's line, a greyed item's command doing nothing in Impulse) and Speakers
keeping the height and playback's place. With a 2→6 crossover on a six-channel bus
(PLUG-22 and PLUG-23) it checks that Mix is dimmed with the mix note under
it over three refreshes, while Gain stays enabled, and that Host channels
names the ignored inputs. Both windows' tests check that the button says
**Outputs** and the six rows show their routes without the 5.1 bus's
speaker names. They take that case's host side,
the six-channel track with the saved crossover restored and activated, from
`SurroundCrossover` in `tests/vst3/view_host.hpp` (CI-67); each attaches its
own view and checks its own controls and note. On the same session,
`host_keys()` checks the keys a host offers the view first (VST3-47): Space
presses Bypass once even when the host also dispatches it, Return in the
Gain box sets one edit, Escape cancels unfinished typing without a later
write on focus loss and a second Escape stays the host's. Space on a
slider, a shortcut and a key with nothing focused stay the host's too.
On macOS, Space and Return each open Plot options' menu once (PLUG-111).
For PLUG-115, `au.editor` sends native Escape events to the Gain and Mix
boxes and checks that even a host change during typing survives at its
original precision. Both Mac tests cancel invalid input, type again
without another click and commit with Return. They also close the
window directly after cancelling a Mix edit and check that Mix stayed put.
On Windows `plot_options()` opens that menu itself with Return and Space as
REAPER offers them, with Return sent to the button, with a click and as a
screen reader does. It reads through UI Automation that the button is a
menu button, open or closed, and through MSAA each item with its submenu,
tick and greying; chooses a smoothing, Show Cursor and Copy Data with the
menu's keys; and hears Copy Data's answer. It keeps a
picture of the open menu, `vst3-editor-plot-options.bmp`.

EDGE-20: `outputs_panel()`, in both windows' tests, works Speakers as a user
does, with the 2→6 crossover on its six-channel bus: a mute, a solo and its
notice with **Clear Solo**, a trim, a delay in each unit, polarity and a name,
each read back from the plug-in; what is typed out of range, and Escape; each
question answered both ways; and the box. It keeps pictures of the panel
(`…-outputs`, `…-solo` and `…-adjusted` beside `vst3-editor`).

EDGE-2 and EDGE-20: `speakers_beside()`, in both windows' tests, puts Speakers
beside Response with the same crossover: the box where both fit, each control
inside its own column and apart from the others, down to the width where both
just fit (on Windows at five display scales), one selection in both, the focus
and the scroll position across that width and back, the sign on the bar, the
input's peak and the next window. It keeps pictures (`…-beside`,
`…-beside-least` and `…-beside-over`, and `…-wide` for what a wide plot
marks), and the macOS test prints that width.
`au.editor` takes the same window through sizes of the host's own. Where the
words on a wide plot go is `wide_mark_places()`, tested in
`native.response_view`.

`aligned_copy()`, in both windows' tests, saves the alignment to a new `.cfg`
from the Choose Filter menu, answers the question after it each way, has a
refusal explained, closes the window under each dialog, and uses the copy. On
Windows it goes through the system's own file dialog; on macOS the panel's
answer is given instead. `window_aligned_copy` in `vst3.adapter` and
`au.adapter` checks what the host is told and the project then holds.

EDGE-19: `bringing_filters_in()`, in both windows' tests, steps through a
folder past a file for another rate and a damaged one, loads a left and a right
file, answers each question about them, loads a folder of sample rates and
reads its table, and steps through a folder of several filters. It checks
that a step moves neither the buttons nor the name, and keeps pictures
(`…-step`, `…-rates` and `…-several`).

EDGE-4: `comparison()`, in the macOS and Windows windows' tests, compares two filters as a user
does: the second added, each side pressed with the pointer and the keyboard,
Match levels, a name typed and cancelled, the reference mark, a file that is
refused, a plug-in out of reach, the removal with the Gain it leaves, Put Back
and No filter. It checks that nothing is cut, overlaps or moves as they switch,
and that the host may close the window under a question or its own switch. It
keeps pictures (`…-comparison`, `…-comparison-b` and `…-comparison-kept`). `window_comparison_edits`
in `vst3.adapter` checks the way from the window to the processor and the host,
and `window_comparison` in `au.adapter` the Audio Unit's.
`blind_comparison()` in the same windows' tests goes from Start Blind Test, with
each answer to its question, to Reveal. It reads every word, tooltip and
accessible name in all four workspaces for anything that names a filter, and
checks where the focus goes and that nothing moves.

PLUG-119: with nothing loaded, both windows' tests check the box's words,
its two buttons side by side, the examples Try an Example lists and that
Response has nothing to choose (on Windows in the main window test, which
opens the menu with Return). `first_view()` then opens a window at 560 ×
640, has a first file refused (both buttons stay) and chooses Concert hall
from Try an Example. It checks the finding's sentence, that the plot gives
the words for Filter only their room and takes it back, that More's first
line scrolls into view, that the cues at the workspace's edges show exactly
while it has more there, Latency's line at the foot (on Windows, its place
in the Tab order too), and the notice while blocks run late, which
Clear Peaks ends, as do ten seconds without one. For that it plays blocks of one frame at 96 kHz, which
leaves fast computers late too. The main window tests do the same for
the words that Mix and Bypass bring. The Windows test reads the fade's pixels, but not under Wine, which misplaces
see-through child windows: the window draws a line there, as in high
contrast.

PLUG-67: the secondary text
follows the appearance it is drawn in rather than the one it was made in,
and the filter facts' headings have tooltips only while a filter is loaded.

The VST3 and Audio Unit editor tests isolate Recent Filters and Response preferences.
CTest keeps them beside the [test log](ci.md#evidence-from-failed-ci-runs).
Direct runs use a fresh temporary folder even if the shell sets
`CONVOLVER_LOG` to a personal log. The Audio Unit test reopens the same
preferences in its child process. Manual logs remain for diagnosis.

Both VST3 editor tests use `delayed_gain_report` (PLUG-102) to hold back a
Gain mode report. The host disconnects the controller from the processor,
then changes mode while the controller still has the previous report.
Without a filter, the old note must disappear. With a filter, the old
number must disappear. Both windows show a read-only ellipsis and tell
screen readers that the gain is pending. On Windows the Mix row moves up
when the note goes. Reconnecting must show the matching note or number
on the next refresh without a second edit.

On Windows `vst3.editor` (`tests/vst3/editor_win_tests.cpp`, VST3-12) opens
the Win32 window the same way, attached to a host window on the desktop, and
works it through its controls as a user would: HWND only, resizable,
twice the width at a content scale of 2, the status and title, the trackbars
and the Latency list, a Gain the host set, a typed value with a decimal
comma and a key on the trackbar each one edit, the Gain mode list leading
the Gain row (Gain's trackbar disabled and its value read-only outside Manual, with the note
under the row), a Latency choice, Bypass, a dropped WAV loaded and the
project marked changed, the Choose Filter menu's commands (sent as
`WM_COMMAND`, so the menu need not open): Reload, a change reloaded on the
second check (not with the automatic reload unticked, nor afterwards) and a
recent file loaded, Copy
Diagnostics on the clipboard, the names UI Automation gives the controls
(what Narrator and NVDA read), the values they read for the Gain and Mix
trackbars after a Gain the host set, a typed Gain, a key and a Mix the host
set (VST3-33: "-6 dB", "50% wet", as a slider's Value through UI
Automation, which Narrator reads, and through MSAA), Tab from control to
control, a resize request
when the folded lines open, a refused file shown in its box with Choose
Filter drawn as the fix and announced once as a UI Automation
notification, heard by a listener on another thread as Narrator would
hear it (VST3-48), the tooltips of the filter's name, its length (the
taps) and an Audio fact (PLUG-73), and `removed()`; then the same mix-note
check as on macOS. The opening-size test compares two unattached views
in Manual and Clip-safe, then checks that the note fits after attachment.
This keeps the host's initial size request separate from later updates to
the Gain row.
TEST-6: the listener has 30 seconds to start, and each announcement 30
seconds to arrive; the test prints how long both took. When the start is too
slow or an operation in it fails, the test names the operation and the
elapsed time, and the listener's thread is stopped and joined first; a
listener started late on purpose checks that message. The test names each
step as it begins and says when `std::terminate` ends it, so a crash shows
the step it was in.
VST3-53: after Plot options' menu closes the listener hears the focus back on
the button, and Copy Data's answer once. PLUG-132: a short and a long name beside
the plot's curve, at three widths and six scales, end before the plot's edge,
drawn as the name alone is wherever they have room; macOS draws the long one
at three widths.
VST3-51: Gain's Value, held by a reader on another thread, is
refused once the window has closed, as UI Automation has let go of the
element.
VST3-52: the status word's pixels on the screen match what its label
paints after Bypassed and after Active again, so a word shorter than the
last shows whole.
PLUG-52: the Gain trackbar follows the taper, a key moves it one step of
it, Ctrl-click puts the default back as one edit, the window keeps its
height and Choose Filter its place after a shorter message, and the reload
note shows after the window is attached again. PLUG-67: the status word's
tooltip follows the status; Ctrl-click resets with one edit while a value
typed in the box was not set; and a window closed on a refusal whose filter
was fixed meanwhile opens without the refusal's height. PLUG-68: a plain
click on the Gain track after typing without Return sets nothing for the
typing: the only edit is the click's own, when the trackbar pages for a sent
click, and the box then shows the setting.
It keeps pictures of the window in the build's `plugins/vst3` folder:
`vst3-editor.bmp` and `vst3-editor-refused.bmp`, and Response at the opening
size as `vst3-editor-response.bmp` and `vst3-editor-response-refused.bmp`.
On macOS the test keeps those last two as `vst3-editor.png` and
`vst3-editor-refused.png`. The VST3 workflow keeps them with the run. For the
same two states both tests print what each part of the window's height gets
(`window heights`, in the job's **Window heights** step), the blank part of
each note's slot included. Under Wine, where a Linux session can run it
cross-compiled with MinGW, it skips the UI Automation names and values and the menu's items as spoken, which
Wine does not give.

The SDK validator runs in default and extensive (`-e`) modes. Extensive mode
pairs 15 speaker arrangements (the adapter must accept or refuse each cleanly)
and adds automation patterns. The validator does not create three tests that
its suite contains: Check Tail processing, Process Input Overwriting and
Parameter Function Name. Patched in by hand during the
[VST3 audit](../review-2026-10/vst3-api-audit-2026-10-23.md), the last two
pass; since VST3-8 Check Tail fails only on FFT rounding residue just after
the reported tail (up to 1.9e-7 for ±1 noise, against its absolute 1e-7
limit, about −134 dB), not on a cut tail. `vst3.adapter` checks the tail with
a margin instead. The validator, the adapter tests and the plug-in
all use Steinberg's SDK code, so CI also loads the bundle in an independent
host, pluginval.

`vst3.sync` (VST3-25, [`sync_tests.cpp`](../../tests/vst3/sync_tests.cpp))
generates sequences of what a host and a user do to one processor and
controller pair: Latency and Gain mode choices, Gain, Mix and Bypass
automation, a preset and a missing file chosen in the window, and an
accepted and a refused restore. It runs every sequence of one and two steps
in every variant, and 300 seeded random sequences of three to five steps,
which may also choose a preset without settings, Latency 64 (the refused
state's) and a second accepted restore, and a host without `setDirty` that
hands every edit straight back to `setParamNormalized` (Audacity 4.0.2,
VST3-17). It also runs the 44 rows of pull request #281's
`latest_action_wins`, the sequences jrp's reviews since VST3-19
found, in every variant with both hosts.
The variants are the connection (direct, a proxy that forwards at once, one
that delivers later, with what it delivers after each step and whether it
delivers between the two calls of a restore), the restore order, whether
the host plays a block after each step, and, for a stopped host without
the delaying proxy, whether automation queued before a restore reaches the
processor before it or after it (only in sequences whose restores are
refused: late automation over an accepted restore is the host's mistake).
Once the host has
delivered everything, one oracle judges each sequence: the controller's
parameters, the host's view of them, the window's settings line, what the
processor plays (its settings, its latency and its impulse response
against a fresh processor restored from the expected state), the latency
the host last read, the saved state and what a processor restored from it
plays must all match the latest step that succeeded, and every host
callback must come on the UI thread, none inside another
`restartComponent`. Gain, Mix and Bypass are judged only
after the host has delivered them in `process()`. Named cases cover two
instances at once and closing one, a processor with no controller, a
restore on another thread in an offline render, a save between a Gain
edit and its delivery, a Latency or Gain mode chosen before the halves
pair, and a host that holds values as float and passes them back to the
controller when it reads them (Ardour 8 and 9). A failure prints the sequence and its variant, for
example `delaying proxy, processor first, playing: W [none] G`;
`--tsv FILE` writes every result, and `--random`, `--seed` and `--length`
change the random part (run `build/plugins/vst3/convolver_vst3_sync` with
them). Before VST3-26 the messages between the halves failed 722 of the
6,248 sequences.

The [VST3 workflow](../../.github/workflows/vst3.yml) runs these tests in
Release builds on Linux (PFFFT), macOS and Windows, with the validator and
pluginval. A second Windows job (CI-71) builds everything for 32-bit x86
(`-A Win32`, vcpkg's `x86-windows-static-md`) and runs the same tests
without pluginval, whose Windows release is a 64-bit program that cannot
load a 32-bit plug-in. The Win32 job also opens the module it just built in
[VSTHost 1.58 x86](https://www.hermannseib.com/english/vsthost.htm)
(CI-83), and the x64 job opens its own in the 64-bit VSTHost (HOST-27). Each
requires a fresh Convolver log from that VSTHost process showing
stereo input and output, a positive sample rate and a positive block size.
The job retains the log for 14 days. This check covers loading and audio
setup. VSTHost comes from an Actions cache of the archive whose SHA-256
`tests/vst3/vsthost.sha256` (x86) or `tests/vst3/vsthost-x64.sha256`
records, and is downloaded only when the cache holds no copy with that
digest. If that download fails, or the publisher's
archive has a different SHA-256, the step warns, names the new digest and
skips the check rather than fail a change it does not concern; after
checking the new release, record its digest in that file
([caches](ci.md#action-versions-and-dependency-caches)). The
workflow's `sanitizers` job (CI-36) runs three Debug builds with Clang on
Linux side by side (the third is the
[Linux window](build.md#the-linux-window-prototype) with its
`window` tests, under ASan and UBSan): every `vst3.*` test the build can run with ASan and
UBSan and the FFTW backend (the validator and pluginval cannot load an
instrumented bundle, so they do not run there, and `vst3.load_timing` skips
itself; no job loads an FFTW bundle in them, since FFTW plug-ins are not
distributed), and `vst3.adapter` alone under ThreadSanitizer with the shipped
PFFFT backend, where `latency_while_playing()` and
`latency_handover_does_not_wait()` replace the processor while another
thread calls `process()`. Every report is printed and any report fails the test; a step
first checks that the test program links the ThreadSanitizer runtime and
that the adapter's compiled code calls into it, so an uninstrumented build
cannot pass.

### pluginval

[pluginval](https://github.com/Tracktion/pluginval) (Tracktion, GPL-3.0) is a
JUCE-based host that runs headless. It is downloaded separately, never linked
into Convolver. Configure with `-DCONVOLVER_PLUGINVAL=/path/to/pluginval` to
add:

- `vst3.pluginval`: pluginval's validation at `--strictness-level 10`
  (`pluginval validate` in pluginval 2, `--validate` in pluginval 1). Open
  and close, state save and restore, bus layouts, parameter fuzzing and
  thread safety, allocations during processing and oversized blocks, at
  several sample rates and block sizes. On macOS and Windows its editor
  tests also open Convolver's window (VST3-11, VST3-12) and change
  parameters while it is open; on Linux, where this test's bundle has no
  window, it passes `--skip-gui-tests`. `CONVOLVER_PLUGINVAL_ARGS`
  adds options; CI adds `--rtcheck;relaxed` on macOS with pluginval 2, which
  can flag real-time-unsafe calls in process callbacks.
- `vst3.pluginval.qt6` and `vst3.pluginval.gtk4`, in place of
  `vst3.pluginval` in a build with
  [the Linux window](build.md#the-linux-window-prototype): the same
  validation with the editor tests, allowed only the window program named.
  pluginval passes a view that opens and stays empty, so the test itself
  also requires that program's window on the screen in `Editor Automation`
  (10 seconds of parameter changes) and in `Background thread state` (a
  state restored), no line about the window in the Convolver log, and no
  window program left afterwards. On Linux, pluginval's other editor tests
  close the view within about 0.1 s of opening it, before a window program can
  show a window, so they test only that starting and stopping one is safe.
  Needs `Xvfb` and `xdotool`. CI's Linux window job runs both.
- `vst3.pluginval.acceptance`: makes presets from a stereo impulse WAV (block
  size 300) and a cross-feed `.cfg` (block size 61), loads each through the
  host's state call, renders noise with `pluginval test`, and compares the
  output with a direct double-precision convolution delayed by 256 samples
  (tolerance 1e-5). A second render must match the first exactly. It needs
  pluginval 2's `test` command and skips itself with pluginval 1.

[`tests/vst3/pluginval_tests.py`](../../tests/vst3/pluginval_tests.py) runs
both. On Linux it uses `xvfb-run` when there is no display (JUCE needs an X
server). JUCE's host only accepts state in its own wrapper (an XML document
holding the component state in JUCE's base64 variant), so the script converts
the preset's component chunk; given raw component state, JUCE leaves the
plug-in empty and it passes delayed dry audio, which the acceptance comparison
would catch. CI's formal run uses the newest full pluginval release (1.0.4 in
October 2026) and records its version and checksum in the job summary. A
newer pre-release (2.0.0-beta3) then runs both tests again: its validation
findings are warnings, but the acceptance test must pass, because no full
release can run it yet
([pre-releases](build.md#pre-releases-and-newer-upstream-versions)). A pull
request runs only that acceptance test with the pre-release; the advisory
validation runs on pushes to `main`, the weekly and manual runs (CI-38). The VST3 CI matrix runs
on Linux, Windows and macOS. None of this proves hard real-time deadlines or
compatibility with every DAW; see [host testing](host-testing.md).

The Audio Unit and LV2 plug-ins get the same validation at the same
strictness, 10, the highest, as steps of their workflows rather than CTest
tests, because pluginval must load a Release build: the Audio Unit as
installed for the runner's user (AU-3), and every LV2 plug-in in the
Release bundle (LV2-3). Both go through
[`tests/plugins/pluginval.py`](../../tests/plugins/pluginval.py), which
holds the shared command line; the VST3 script uses it too. Given a bundle,
pluginval tests only the first LV2 plug-in it lists, so
[`tests/lv2/pluginval_tests.py`](../../tests/lv2/pluginval_tests.py) copies
each plug-in into a bundle of its own and validates each. To run them
locally:

```sh
python3 tests/lv2/pluginval_tests.py /path/to/pluginval build/lv2/convolver.lv2
python3 tests/plugins/pluginval.py validate /path/to/pluginval \
  ~/Library/Audio/Plug-Ins/Components/Convolver.component
```

Both workflows use the newest full release for the formal result and run
the newest pre-release afterwards as a warning only, on pushes to `main`,
the weekly and manual runs but not for pull requests (CI-38); on macOS the
pre-release adds `--rtcheck relaxed`. These runs load the plug-ins without a
filter; audio with a filter loaded is checked by the PLUG-2 harnesses, the
VST3 acceptance test and the Audio Unit's [AVAudioEngine render](#avaudioengine-render).

#### pluginval in a random order

CI runs pluginval's tests in their own order. With `--randomise`,
`Plugin state restoration` can fail with "Gain not restored on
setStateInformation" (VST3-54, 28 December 2026). There are two causes, both
in how the host handles its own changes:

- **The host has not passed on a change it made** (seeds `0x1818499` and
  `0x33`). The fuzz test runs just before and plays no audio, so the state
  that pluginval reads lacks the value it then compares. The SDK's `adelay`
  sample fails the same way.
- **JUCE takes an old value back** (seed `0x6a2c5a9`). When Status changes,
  the controller calls `restartComponent(kParamValuesChanged)`, and JUCE reads
  every value again (`resetParameters()`). A change made off its main thread
  reaches the controller up to 1/60 s later, and JUCE does not deliver those
  that wait before it reads, although it does before it saves or restores a
  state. JUCE 8.0.3, which pluginval 1.0.4 uses, and 9.0.7 do the same.

One added line, `parameterDispatcher.flush()` at the start of
`resetParameters()`, cures the second: with JUCE 8.0.3, pluginval 1.0.4 built
here failed on that seed in 17 of 36 runs without it and in none of 36 with
it. A small JUCE host that automated Gain on its audio thread, in bursts of
50 ms with one Bypass change near each, showed an old Gain after 475 of
3,000 bursts, and its plug-in played the old Gain after one. With the line,
neither happened in 2,800 bursts. (JUCE 8.0.3 and 9.0.7 together, Linux.)

Convolver keeps the call, and the guide states
[what a user can meet](../use/plugin-hosts.md#hosts-built-on-juce). A host
that keeps a copy of Status learns of a new one only by that call while no
audio runs, as in that test. Holding it back until automation pauses would
make Status late in every other host while automation runs, and could not
see a change that JUCE has not passed on at all, which is the case that
reaches the sound.

### Pedalboard

[Pedalboard](https://github.com/spotify/pedalboard) runs the VST3 bundle
through JUCE. The [test](../../tests/vst3/pedalboard_tests.py) loads a
48 kHz stereo preset and compares the output with direct double-precision
convolution (absolute error below 1e-5). It plays 512-frame blocks and
then tests a fresh instance with blocks of 17, 63, 127, 257 and 1023 frames.
With `reset=False`, echoes from earlier blocks must survive each increase.
A separate instance must play exact silence at 44.1 kHz and match the
reference again on return to 48 kHz (HOST-24).

The Linux VST3 job requires Pedalboard and NumPy. Cloud sessions record
the Python interpreter for this test in `~/.cache/convolver-setup.txt`.
For a local
[VST3 Release build](build.md#vst3), install them in the Python environment
CMake selected. The test skips with code 77 if they are missing. It needs
runtime validation and the preset tool.

```sh
python3 -m pip install pedalboard numpy
ctest --test-dir build-vst3 -C Release -R '^vst3[.]pedalboard$' --no-tests=error -V
```

### Audio Unit tests

Seven CTest tests run when the adapter is built (label `au`, with
`au.load_timing` under label `timing`):

- `au.harness`: the PLUG-2 comparisons through the Audio Unit API, with
  filters loaded as `.aupreset` dictionaries and latency and tail converted
  from seconds.
- `au.adapter`: what is specific to Audio Units: the channel pairs offered,
  rejected formats, latency and tail in seconds with change notifications, the
  `ClassInfo` keys, foreign, damaged, newer and failed presets with the failure
  record each leaves (read through a custom property, 64800, that exists for
  the tests only), an initialization that cannot build its processor, the
  log with bypass on (a refused replacement and a start say what bypass
  plays, `bypassed_log_lines`, PLUG-39 step 4), bypass
  switched from another thread while rendering, the output silence flag, no
  C++ allocation while rendering, and the settings (AU-7): parameter info,
  defaults and clamping, Gain and Mix in the audio, and saving and restoring
  them with `ClassInfo`, including a preset without settings, one whose
  Convolver state carries a VST3 state's settings (ignored, PLUG-39 step
  1b), malformed parameter data and a rejected preset, and the Status text and start line
  with them (no filter at Gain −20 dB, a refused first load at Mix 50%).
  Latency (PLUG-10): its parameter info and value names, rounding and
  clamping, the reported latency and its notification when chosen
  uninitialized, an impulse delayed by exactly the chosen frames, a choice
  made while initialized applied with its notification and log line, one
  set from a pre-render notification on a new audio thread (no allocation
  on that thread) and one set from the input callback during a render on
  the main thread (no deadlock), a choice applied while a render waits in
  its input callback (PLUG-39 step 3c: the new latency is reported without
  waiting for the render, the old processor is not freed while the render
  holds it, even by a save meanwhile, the next save frees it
  (`freeing_processor_for_tests`), and an impulse after it comes out 1024
  frames later), choices from two threads at once while
  rendering (afterwards the reported latency is the last choice and the
  audio has it; the sanitizer job runs it under ASan and UBSan, which catch
  a freed processor only if the timing hits it), out of memory at each
  allocation the worker makes for a change (the reported latency always
  matches the audio, and a change that plays is never logged as failed),
  a change whose processor cannot be built after a load has cleared a fault
  (ROBUST-8: `latency_preparation_for_tests` makes it fail; the latency,
  the log line and Status, still Active, show it changed nothing else),
  and saving and restoring it, also after the unit has started
  (GarageBand's order). PLUG-26's `chosen_preset()`: a `.vstpreset` chosen
  through the window's property 64002 sets its filter and its Gain, Mix and
  Latency, one without settings leaves them, and another plug-in's preset, a
  damaged one and one with no filter are refused with a Fix, changing
  neither. PLUG-53's `preset_name_heading()`: a named `.aupreset` from the
  menu heads the window with its own name and the filter file's name in
  the file details, `ClassInfo` keeps both and a second unit restores
  them, a WAV chosen afterwards shows its own name and clears the preset
  name, a named `.vstpreset` from Choose Filter shows its name and an older
  one its file's, and an older `.aupreset` its saved name. PERF-64's
  `report_count()`: property 64003 stays the same over idle reads and
  moves for a Gain change, a load and initialization. Where a check needs the Latency work to have
  finished (no second notification for an unchanged choice; the log line
  after an allocation failure), it waits for a completion witness rather
  than a fixed time (AU-14, from jrp's reviews of `db54160` and `5f47ecb`):
  each unit numbers its requests, and each run of its work, once it has
  logged and told the host, reports the number it had seen when it began,
  with the unit (`latency_progress_for_tests` in `plugins/au/effect.hpp`;
  a lock-free increment per request in the component). The test waits for
  the unit it changed; a second unit's finished work does not count, which
  a two-unit case checks with the first unit's run held. The wait's 10 s
  deadline only catches a deadlock. Closing the unit is also tested at
  chosen stages (PLUG-21): a run of the Latency work is held at its start
  through `latency_started_for_tests`, alone and with another change queued
  behind it, while another thread closes the unit; the run is released only
  once closing has cancelled the work and is about to wait for it
  (`latency_closing_for_tests`), so closing must wait and the queued run
  never starts. A 60 s watchdog names a step that does not finish. A run
  is also held at the end of the part that holds the control lock, after
  it has looked for a bypass change (`latency_locked_for_tests`), while the
  host switches bypass on and then off: the setter must return without
  waiting, and only a later run, which the setter must ask for, can show
  the change, so the check needs both halves of the fix (AU-16, the
  intermittent "bypass not shown" failure made deterministic). The same
  hold with no filter, behind a Gain mode run that has nothing of its own to
  tell, must still notify the report listener and leave the Status text
  saying whether bypass is on, though the Status value stays No filter
  (`bypass_without_filter_while_latency_work_holds_lock`, AU-20). With a run
  held the same way after a load, the report must come back within 10 s
  saying Active at 48000 Hz, and Bypassed once the host switches bypass on,
  without waiting for the lock (`report_while_latency_work_holds_lock`,
  PLUG-30: the report is built from the diagnostics snapshot). The test
  sets these hooks once, before any unit exists, and publishes each hold
  through an atomic pointer only once the hold is complete (AU-3); leaving
  a test, even on a failed check, releases a held run, so that closing the
  unit then cannot wait for it for ever.
  ThreadSanitizer does not treat the dispatch source's wake-up
  (`dispatch_source_merge_data`) as ordering the waker's writes before the
  run, so a hook or hold set just before a wake was reported as a race
  (four reports at `3c57325`, all in the test). The component does not rely
  on that ordering: the Latency work reads what the host thread wrote under
  the control lock or from atomics. A new test that hands data to the
  Latency work must do the same.
- `au.log_evidence`: the adapter test's Convolver log, the file CTest
  names in the build folder
  (`plugins/au/test-logs/au.adapter/convolver-tests.log`), reaches the
  [CI evidence](ci.md#evidence-from-failed-ci-runs) after the test aborts, as a
  sanitizer report does, and after it is killed (CI-27). Each run starts
  with a log past 1 MiB, so the line it writes rotates the earlier text to
  `.old`, and both files must be collected.
- `au.editor`: the window (AU-6). `details_scroll` checks that the
  workspace keeps its place across refreshes and new details, that each
  workspace keeps its own place, and that with a refusal showing, opening
  Technical details leaves the frame and the host window as they were with
  the workspace's scrollbar in sight (PLUG-109, PLUG-110). PLUG-110's
  regression test is in `files()`: loading filters, a refused file and its
  recovery, watching, bypass, every workspace in turn, Technical details
  opened and closed and each Gain mode leave the frame and every playback
  control where they were. The report and diagnostics properties
  (types, read-only, change notifications; the report decodes whole) for a stereo preset on a mono
  track (and a preset restored again and again, whose identical failure is
  logged once), then the view the factory makes, attached to an off-screen
  window: its opening size, 560 by 640 points with no size remembered,
  whatever size the host offers, four idle refreshes building no
  report and a Gain the host changed building exactly one at the next
  refresh and none at the one after (PERF-64; the unit runs in the test's
  process, so a host's cross-process transport is not covered), the message (problem, what plays, and
  the Cause and Fix rows), Choose Filter highlighted as the fix's button (no
  second button in the message), the note's row, the Host and signal facts, and Copy Diagnostics and
  Show Log in Finder at the right of the disclosure row, in that order, the folded
  technical details, opened, scrolling the workspace without moving the
  frame, the disclosure or Gain, and closed again, the Audio facts (the mono track's Channels line marked
  as a problem in words), the heading (the filter's name and status), the Gain and Mix sliders (ranges,
  a slider setting its parameter, a value typed through the field editor
  setting it and keeping the box's focus after Return, clamped at the
  range's end, text that is not a number changing nothing, the reset that
  Option-click does, a reset or a slider move dropping a value half typed
  in its own field so that leaving it changes nothing, while the other
  slider leaves it alone, typing again after Return, a box left unchanged
  setting nothing (neither its rounded text nor a value older than a host
  change), a host change moving the slider while a half-typed Mix stays
  in the field, and a restored preset updating that field after Return
  while it still has focus), the window following the
  host window's light and dark appearance, EDGE-2's view resizing with its
  host's window (PLUG-110: every frame the host sets taken and laid out
  for, the plot taking the extra width and height, Plot options at the end
  of the first row at 760 points and at the least width, its items
  greyed where they do not apply and a greyed one doing nothing, nothing
  remembered for a size that is not the user's, and a size set during a
  live resize remembered as the user's and the next window opening at it), the Gain mode menu leading the
  Gain row (a choice setting the parameter, the Gain slider dimmed while
  its box or the note under the row says what plays, and a host change
  back to Manual re-enabling the Gain slider). A separate check (PLUG-102)
  holds the previous AU report at the window during a menu change.
  With no filter, the old note must disappear. With a filter, the old
  number must disappear. The box shows a read-only ellipsis and the
  slider tells screen readers that Gain is pending. With the regular
  timer disabled, the menu's one-shot refresh must update the display
  and accessibility value from the new report without another edit.
  The test also checks the Latency menu
  (its choices, the time it adds, a choice setting the parameter and the
  Latency row showing the new latency in use, a host change moving
  the menu), its status and
  text before and after the fix, Copy Diagnostics (onto a
  private pasteboard), the accessibility names (AppKit sets the buttons'
  roles itself and need not report them on a runner), and that a closed
  window stops reading the unit. Then filter files: the Choose Filter
  pull-down is shown with Choose File… and a dimmed Reload, and the window
  accepts dropped file URLs (neither the
  file dialog nor a drag is driven: a headless runner has no user to answer
  them), then the view's load step, which both use: a stereo WAV plays, the
  heading, the reference lines and the load property name it, and the saved state equals
  `filter_file_state()`'s with the same reader; the accepted file sends
  `ClassInfo` and `PresentPreset` notifications and becomes the present
  preset, whose name the saved state carries and a restore in another unit
  brings back; a mono WAV and a missing file are refused with the file
  named (the note under the heading names the refused file), the stereo filter still playing and saved and the preset name
  kept; on an empty unit a refused first file leaves it silent. PLUG-52:
  a slider drag, a typed value and Option-click each send one begin and
  one end change gesture, the Gain slider follows the taper, the window
  keeps its height and Choose Filter its place after a shorter message,
  the reload note names the watched file, the refusal names the file in
  the message and its path in the reference lines, Host block size is a
  reference line, and the Latency row says "No added delay" at 0 frames. The
  dialog's answer is driven in two steps (`startChoosing`,
  `finishChoosing:URL:`), without a dialog or the mouse: only the pending
  request loads, once, while the view is in an open window; a request
  replaced by a newer one, a cancelled dialog, and an answer arriving after
  the host closed the window (keeping the view in it) load nothing. Then
  responsiveness, without timing: a restore on another thread is held open
  while it holds the control lock (the adapter's `load_started_for_tests`
  hook, null in the component), and a report read must return within 10 s
  with the report of what plays until then, from the diagnostics snapshot
  ("No filter"); once the load is released the report
  says Active within 10 s (the restore also wakes the Latency worker, which
  may hold the lock a moment longer). A file chosen in the window is read on
  the main thread, so this does not cover it. Then faults: invalid input rendered, the
  report says Audio fault and keeps Render's fault value, and repeated reads, as an
  open window makes, log the faults once. The AU workflow's `auval -strict`
  step also requires `Cocoa Views Available: 1`. TEST-8: `usable_everywhere`
  opens the window from a view controller, as GarageBand's view hosting
  does, at each of `tests/native/usable_sizes.hpp`'s sizes (560 by 640 to
  3440 by 1440 points, and 420 by 360 forced) through no filter, a filter,
  Bypass, a refusal and each workspace, and checks that Choose Filter, the
  whole status word, Bypass, the workspace bar, the workspace and playback
  are in view, and that nothing in the problem's notice reaches its box's
  edge; forced smaller, only Bypass. It runs at 1x: AppKit lays out in
  points, and CI's Macs have a 1x screen. AU-28: `hosting_service_size`
  names the program AUHostingService (`setprogname`) and checks that a
  remembered 1200 by 900 is not used there, and is in this program.
- `au.bundle`: the bundle's codes and version against the
  [identity registry](plugin-identities.md), a single exported symbol
  (`ConvolverAUFactory`), only macOS's own libraries linked (`otool -L`; a
  sanitizer build's runtime aside; a build with a fallback library only
  lists them), the licence files and the signature.
- `au.lifecycle` and `au.load_timing`: the PLUG-7 lifecycle sequence
  comparisons ([lifecycle sequences](#lifecycle-sequences-plug-7)) and the
  loading-responsiveness timings ([load timing](#load-timing-perf-9)).

The tests register the unit inside the test process with
`AudioComponentRegister`, so they need no installation. The
[Audio Unit workflow](../../.github/workflows/au.yml) runs them on macOS, then
installs the component for the runner's user and runs `auval -strict` and
[pluginval](#pluginval). Its `tests/au/remote_view.swift` opens the installed
unit's window as GarageBand does, out of process through Apple's view
hosting, and in process. The probe temporarily replaces the current user's
Response preferences to remember 1200 by 900. It stops on a read error
and restores the original on exit. If interrupted, look for the original
beside `response-view.txt` with the suffix `.remote-view-<UUID>`.

Out of process it
must open at 560 by 640 (AU-28) and keep that size when given another, in
process at the remembered size and then the given one, never collapsed to
the top line (AU-26). AU-27: it finds Choose Filter, Show, Gain and
Latency as labels (not words in prose) on elements wholly inside the
window, through its accessibility, the view's own or the system's, or
else reads each label from a capture of the window with Vision's text
recognition, waiting for each step by polling up to a time limit; a
resized window must then keep its size for 2 seconds. It prints each
stage as it begins and, after 90 seconds without a result, names the one it
is waiting in: macOS making the unit, macOS giving its view, or a check of
the window. The same job then runs two Debug builds, each in a
folder of its own and even when a Release step failed (CI-51; they were two
more macOS jobs): the AU tests again with ASan and UBSan, built with the fallbacks
(`CONVOLVER_AU_FILE_READER=LIBSNDFILE`, `CONVOLVER_FFT_BACKEND=FFTW`) so that
they keep working, and `au.adapter` alone under ThreadSanitizer (AU-3), built
with the defaults the packages use. There it switches bypass from another
thread while rendering, sets the Latency from audio threads and holds the
Latency work's lock while bypass changes. Every report is printed and any
report fails the test; a step first checks that the test program links the
ThreadSanitizer runtime, so an uninstrumented build cannot pass. Last, a
Release build with `-DCONVOLVER_FFT_BACKEND=PFFFT`, the Mac's alternative to
Accelerate (FFT-7), runs every AU test except load timing. This includes
`au.bundle`, which checks that PFFFT's and Ooura's notices are inside the
component. The Mac ships Accelerate, so on pull requests only
[relevant ready changes](ci.md#portable-code-on-a-ready-pull-request)
run the PFFFT suite (CI-86, CI-115). Named host results (Logic, GarageBand, SoundSource, Live, REAPER, FL Studio) are
AU-4.

### AVAudioEngine render

After installing the component, the Audio Unit workflow plays the
[first-use fixtures](#plug-in-comparisons) through it with Apple's own
hosting stack (AU-15): AVAudioEngine in offline manual rendering mode, with
the unit as an `AVAudioUnitEffect`. This shares no code with Convolver's
tests or with pluginval. It is a workflow step, not a CTest test, because it
needs the component installed for the runner's user, as pluginval does.
[`tests/au/avaudioengine_render.swift`](../../tests/au/avaudioengine_render.swift)
applies an `.aupreset` from `convolver-preset` through `ClassInfo`, then
feeds the input through the engine's input node and renders. Each case uses
a block size that is not a multiple of the engine's 64-frame first block.
The first three restore the preset before the engine starts, as a host
restores a project, at the default Latency (AU-15): mono (1 in, 1 out) at
61 frames, the stereo cross-feed (2 in, 2 out) at 300 and the crossover
(2 in, 6 out, discrete channels) at 1000. The others follow the hosts'
other orders of events (AU-18):

| Case | Order of events | Latency |
| --- | --- | --- |
| Mono at 44.1 kHz, 509-frame blocks | GarageBand's: the engine starts the unit at its defaults and renders, then the preset is restored on the running unit, at GarageBand's fixed rate on a mono track (the fixture's samples, filter included, labelled 44.1 kHz) | 0 |
| Stereo, 300 | GarageBand's, then Latency chosen through its parameter while the engine runs | 1024 |
| Crossover, 1000 | Restored before starting, then Latency chosen while the engine runs | 256 |
| Stereo, 250 | A project's round trip: one unit takes the preset and Latency, and a second, restored from the first one's `ClassInfo`, plays | 512 |

After a change made while the engine runs, the renderer renders silence and
runs the main queue until the Status parameter reads Active and the unit
reports the new latency, at most 30 seconds. Both change when the
replacement is accepted, before the audio thread has filled its latency (its
whole wait in silence) and finished the 5.33 ms crossfade of a
[live replacement](plugin-contract.md#initial-restoration-and-live-replacement),
so silence renders on for the latency and 50 ms more before the input
starts: the test checks the filter that plays after the change, not the
crossfade, which `tests/plugins/lifecycle.cpp` and
`native.host_settings` check against the oracle.
[`tests/au/avaudioengine_tests.py`](../../tests/au/avaudioengine_tests.py)
checks that the unit reports the case's latency and that nothing comes out
before it; for a Latency chosen while running, that the host's property
listener was called after the change while the unit reported the new
latency (AU-17's notices on the main thread), not just at initialization. After the
latency, the output must match the fixture's `expected.wav` from the direct
double-precision oracle within 1e-5. It prints the worst error: on CI's
macOS 26 runner at `07ad81f` (21 November 2026), 5.96e-8 to 8.94e-8 for the
AU-15 cases and 7.45e-8 (GarageBand's order), 1.79e-7 (then Latency 1024),
5.96e-8 (Latency 256) and 1.94e-7 (round trip) for AU-18's. To run it on
a Mac with the component installed and Xcode's command-line tools:

```sh
python3 tests/au/avaudioengine_tests.py build-au/convolver-preset
```

The next step restores, with the same renderer, the `ClassInfo` each
published preview's Audio Unit saved (COMPAT-1,
[files kept from releases](../../tests/upgrade/README.md)):
`run_upgrade.py --au-render` gives each kept state to the renderer as its
preset, in blocks of the size `au.json` records, and requires the latency
the release reported, silence before it (every sample finite and within
the bound) and the expected audio within `upgrade.cli`'s bound after it.
[`harness_tests.py`](../../tests/upgrade/harness_tests.py) (in pre-commit)
checks, without macOS, that a NaN, an infinity or sound before the latency
fails that comparison. The renderer's `--parameter ID=VALUE` and
`--save PATH`, with `--round-trip`, are what
[`capture_au.py`](../../tests/upgrade/capture_au.py) used to make those
states from the release's own unit.

### LV2 tests

`ctest -L lv2` runs:

- `lv2.harness`: the PLUG-2 comparisons with the plug-in hosted by lilv. All
  cases pass; the restore-before-setup cases and the tail checks are skipped,
  as described above.
- `lv2.adapter`: the bundle's plug-ins and ports through lilv; instantiation
  refusals; the status port, log messages, saved state and failure record after
  good and bad loads (a refused replacement with bypass on is logged as
  what bypass plays, PLUG-39 step 4; the record through an unadvertised
  extension that exists
  for the tests only); presets written by `convolver-preset` and lilv's own
  state round trip; long `run()` calls; filter files through the worker, run
  on a thread, synchronously (as when a host free-wheels) and with answers
  delivered inside `run()`, without a worker, and with scheduling that fails.
  `refused_responses` checks status, notifications, saved paths and audio
  when the host accepts work but refuses the answers, including after a
  restore or with requests worked out of order (ROBUST-30). Other cases cover
  failed files of every kind; a file chosen again while its filter plays,
  whose tail rings on exactly as without it, and the same name with changed
  contents, which loads, and state carrying a VST3 state's settings, which
  plays exactly as state without them (PLUG-39 step 1b), and both exactly as
  the same state restored before the activation; a filter file too large to save (PLUG-12: two
  paths of 8,388,608 samples, refused with the original kept, playing and
  saved, or as a silent failed first load); rapid choices; the two preparation-window cases,
  with `work()` paused (through a second test-only extension) after
  preparation and after its last check while a newer request arrives, and a
  failed read overtaken the same way; restore with an answer outstanding;
  teardown with work queued; the Gain, Mix and Latency ports (LV2-7: their
  ranges, the sound at each, a new Latency through each kind of worker and
  without one, one Latency request queued at a time, a value chosen again
  after the worker read a newer one, a first load refused while a new
  Latency is built, and teardown before a worker that, like JUCE's, still
  runs a queued Latency or Gain mode request, or fault report: LV2-9);
  deactivation and teardown at each pause point
  (PLUG-21: `work()` held after reading, after preparation and after its
  last check while another thread deactivates, and released only once
  `deactivate()` has signalled, through the same test-only extension, that
  it found `work()` holding the lock and is waiting; reactivated,
  the new filter plays and is reported and saved; closed, with a newer
  request queued, nothing is used after it is freed; a 60 s watchdog names
  a stage that never finishes); a request a host drops at deactivation;
  and state with a path (mapped, PipeWire's bare value,
  an unusable embedded copy, lilv's own state files). Cases taken from the
  shared contract and the LV2 specification rather than from the
  implementation: a first file refused by `run()` is
  silent within 64 frames with no control call, and an empty state map resets
  to an empty instance (over a filter, a file, a failure, and with loads
  outstanding). PLUG-53 (`preset_name_state`): a restored state's preset
  name is saved again, also after a restart, and a file chosen afterwards
  saves none. Sequences of these operations are `lv2.lifecycle`'s, and the
  transitions during audio (crossfades, a rejection while playing) are the
  harness's cases.
- `lv2.upgrade`: each LV2 state kept from a published release (COMPAT-1)
  restored through lilv, ports included, as a host reopens a session, in the
  bundle loaded from its folder ([`lv2_render.cpp`](../../tests/upgrade/lv2_render.cpp));
  the latency port must report what the release reported, and the render
  must match the release's own by the rule `upgrade.cli` uses.
- `lv2.exports` and `lv2.fft_symbols`: the library exports only
  `lv2_descriptor` and does not use a shared FFTW.

The [LV2 workflow](../../.github/workflows/lv2.yml) runs these under ASan and
UBSan, runs `lv2.adapter` again under ThreadSanitizer for the worker's threads,
and runs `lv2lint` and [pluginval](#pluginval) on every plug-in in the
Release bundle, with the newest [packages](build.md#supporting-libraries). The three run as
separate jobs side by side; the sanitizer jobs build only what their tests run
(the `convolver_lv2_tests` target, or the adapter test and the preset tool).
lilv's `lv2apply` cannot host Convolver: it offers plug-ins no features, and
Convolver needs `urid:map` for its state (lv2apply 0.24.22 then crashes rather
than reporting the refusal).

### Ardour, headless

A job of the LV2 workflow and one of the VST3 workflow play the plug-in in
Ardour, a full DAW whose LV2 and VST3 hosts are its own code rather than
lilv's, Steinberg's or JUCE's (HOST-5, HOST-9). Each is a job of its own,
not a CTest test, because it needs Ardour.
[`tests/plugins/ardour_tests.py`](../../tests/plugins/ardour_tests.py) runs
Ardour 9's headless tools from `PATH` (`ardour9-lua`, `ardour9-new_session`,
`ardour9-export`, and `ardour-vst3-scanner` from Ardour's library folder);
the bundle it is given, `convolver.lv2` or `Convolver.vst3`, chooses the
format. Its cases are [first-use fixtures](#plug-in-comparisons) at a
Latency:

| Format | Cases |
| --- | --- |
| LV2 | Mono (1 in, 1 out) at Latency 0 on both kinds of track; the stereo cross-feed (2 in, 2 out) at Latency 0 on a Strict-I/O track; the crossover (2 in, 6 out) at Latency 0; the stereo cross-feed at 1024 and the crossover at 256 |
| VST3 | The stereo cross-feed at Latency 0 on a Strict-I/O track and at 1024; mono at Latency 0 on both kinds of track |

**Which Ardour.** The jobs test Ardour's newest release (HOST-25), as users
who download Ardour get it, because Ubuntu 26.04, which CI runs on,
packages 9.0. The newest release is the one Ardour's release page,
`https://ardour.org/whatsnew.html`, announces in its title (the page
Ardour's update notice links to), not the newest tag: Ardour tagged 9.12
on 20 December 2026 and withdrew it, and on 22 December its tag was still
listed in Ardour's repository and the GitHub mirror. The
[`ardour` action](../../.github/actions/ardour/action.yml) names that
release and its tag's commit in Ardour's repository, git.ardour.org
([`ardour_build.py newest`](../../tests/plugins/ardour_build.py); it fails,
saying why, if the page names no release or one without a tag, and lists
any newer tag it passes over), restores its build from the Actions
cache, or else builds it with `ardour_build.py build` (Ubuntu's build
dependencies for its own `ardour` package, then Ardour's `waf` with the
Dummy backend; 20 to 33 minutes) and caches the installed folder. A job
builds only when no cache entry it can see has the key (the release's
commit, the runner image and the build script): the first run of a new
release, where both workflows can build at once, again after a change to
`ardour_build.py` or 7 days unused, and in a pull request whose own
entries do not have it yet, as GitHub keeps a pull request's entries to
that pull request. A restored build installs only the Ubuntu packages its
build recorded (`runtime-packages.txt`). The job summary names the release and commit.

A track the script adds is Flexible-I/O unless the case asks for
Strict-I/O (`Route::set_strict_io`), which is what Ardour's window gives a
new track by default (the `strict-io` preference) and which keeps the
track's channel count through its plug-ins. A crossover cannot play on a
Strict-I/O track in either format, since the insert keeps 2 outputs, so
the crossover cases run on Flexible-I/O tracks. Since Ardour 9.11, a mono
track gives the VST3 1 in, 1 out on either kind of track (Ardour's
`41cddfe`; until then its mono request reached Convolver as no channels,
HOST-10), so the VST3 `mono` case on a Flexible-I/O track checks what the
retired cases that set its channels by hand checked. A VST3 crossover is
not run: Ardour cuts a request for more channels than the plug-in's
default bus (2) to that width (`VST3PI::request_bus_layout`), even when the
outputs are set by hand in Pin Connections. On Ardour 9.11 (and on the
withdrawn 9.12 tag), a stereo track with the outputs set to 6 by hand still
ran Convolver at 2 in, 2 out; jrp reported it to Ardour on 22 December
2026. The script prints Ardour's natural streams, its count of
the plug-in's pins, and the insert's channels on the track side, for the
record; the export, checked against the oracle, is what the test asserts.
For every case it prints the layout lines the Convolver log gained while
recording and while exporting (`Started at`, and any declined offer,
`The host offered ...`), which say what the plug-in was given, and the
whole log when the export fails. Ardour (9.0 to 9.11) names every VST3
parameter that cannot be automated (Gain mode and Latency) "hidden" and
leaves it out of its generic controls, while its LV2 host lists all four
settings by name; the script prints each input parameter's name, and finds
the VST3 Latency parameter by its shape: the one input with as many entries
as the Latency menu. For each case:

1. `convolver-preset` makes a preset from the fixture's filter: an LV2
   preset bundle on `LV2_PATH`, or a `.vstpreset` in
   `~/.vst3/presets/Convolver/Convolver/`, where Ardour lists VST3 presets
   (`HOME` is a temporary folder). For VST3, Ardour's
   `ardour-vst3-scanner` first indexes the bundle in `~/.vst3`, as Ardour's
   window does when it finds a new one; the headless tools list only
   indexed plug-ins, and only while the module is older than the index in
   whole seconds, so the test dates its copy of the bundle a minute back
   (a bundle built in the same second as the scan was listed as nothing,
   intermittently, in CI). `ardour9-new_session` makes a session whose master bus
   has one channel per plug-in output.
2. [`ardour_session.lua`](../../tests/plugins/ardour_session.lua), run by
   `ardour9-lua` on Ardour's Dummy backend, adds a track with the plug-in,
   loads the preset from Ardour's preset list and sets the case's Latency
   through Ardour's parameter; within 10 seconds Ardour must report that
   latency for the plug-in, without the session being reopened. It records
   the backend's white noise onto the track, turns off the region's fades
   and bypasses the panners. It then starts the take 9600 frames into the
   session, after the ramp Ardour's gain stages make at the start of an
   export (0.3 % low after 1000 frames), and saves the session.
3. [`ardour_reopen.lua`](../../tests/plugins/ardour_reopen.lua), a second
   `ardour9-lua` process, reopens the session: the restored plug-in must
   report the Latency the session was saved with. At Latency 0, the
   default, this shows nothing; the 256 and 1024 cases test the restore.
4. `ardour9-export`, a third process, restores the session, plug-in state
   and Latency included, and exports it offline with Ardour's latency
   compensation. Any failure, or no end within 2 minutes, fails the test.
5. The export must match the direct double-precision oracle applied to the
   recorded take within 1e-5, with no offset (Ardour compensates the latency
   the restored plug-in reports, so a session saved at Latency 1024 plays in
   time) and with the whole tail.

The last case in each format turns on **Report filter delay** (EDGE-13) for a
linear-phase filter with a delay of its own of one second, at Latency 1024.
Ardour must report 49,024 frames in both processes, and the export must have the
middle of the filter in time with the take, and what comes before it earlier.

On Ardour 9.11, built from source on Ubuntu 24.04 on 22 December 2026
(HOST-25), every case passed, the worst error 5.17e-8 for LV2 and 5.68e-8
for VST3; the case with a filter's own delay passed on 28 December 2026, the
worst error 4.7e-8. A failing comparison prints the shift at which the export matches
best and the region's position in the session file.

The script gives the new track's route group as an empty
`ARDOUR.RouteGroup()`, as Ardour's own scripts do; given `nil`, Ardour 9's
Lua tool crashed (HOST-7).

The tests run every Ardour process with `ARDOUR_NO_PATCHFILES=1` (HOST-8).
These audio sessions need no MIDI instrument names, and a short-lived
Ardour tool can abort while shutting down its MIDI patch loader
("FATAL: exception not rethrown"): 7 of 11 session creations in five CI
runs on 9.0; on 9.11, 24 and 27 of 30 session creations and 4 and 12 of
20 reopenings in two series, none with the setting. Every Ardour process must exit successfully, and
the test also fails if glibc prints that message on standard error even
when the process exits with status zero.

Before each Ardour process, the test removes `session_port.rc`, in which
the process before it left where Ardour's audition, click and timecode
ports were connected (TEST-13). When Ardour 9.11 has read that file, its
audio backend's thread rewrites the record in
`Session::update_misc_port_state` while the main thread writes it out in
`Session::save_misc_port_state`, with no lock between them, and the process
can end with signal 11 as `ardour9-new_session` saves its new session: 19
of 240 session creations with a `usleep(0)` preloaded into both threads'
work on the record, none of 240 without the file (27 December 2026). A
process with no such file to read keeps no record to rewrite. jrp reported
it to Ardour ([issue 10610](https://tracker.ardour.org/view.php?id=10610)),
which put a lock round both the same day, in commit `0b1eb08a26`
(9.11-82), after 9.11. Built from source, the commit before it crashed in 22
of 480 creations with that library and the fix in none of 480. A second
writer of the record, `Auditioner::output_changed`, is still outside the
lock: it crashed the fixed build only with delays that hold its short
opening open. Keep `forget_ports()` in
[`ardour_tests.py`](../../tests/plugins/ardour_tests.py) until CI builds a
release that has the lock round both, and then remove it with its test.
The race does not explain the two crashes CI saw in `ardour9-lua` on 25 December:
they came while it reopened a session, which saves none, and their cause is
not known.

In CI, a process that crashes (signal 11 or 6, for example) leaves a core
dump, and the test prints every thread's stack from it with gdb (TEST-13).
The [Ardour action](../../.github/actions/ardour/action.yml) sends core
dumps to a folder it names in `CONVOLVER_ARDOUR_CORES` and installs gdb;
before the first case, the test crashes a `sleep` on purpose and warns if
gdb could not read its core dump.

[`ardour_harness_tests.py`](../../tests/plugins/ardour_harness_tests.py)
checks the exit-status rules, the backtraces from core dumps, the tool
lookup, the export's single attempt and the build script's choice of
release and package list in pre-commit.

Older Ardour releases needed more: Ardour 8's Lua tool took `nil` for the
route group, Ardour 8.4's export sometimes corrupted its heap and aborted
or hung (so the test tried it again), and before 9.11 the VST3 mono cases
set the plug-in's channels by hand and waited for Ardour 8.4's restart.
None of that is needed on 9.11 (100 exports, none failed); the evidence is
[archived](../archive/test-results/2026-12-22-ardour-9.11/README.md).

Ardour's configuration and home folder go to a temporary folder;
`CONVOLVER_ARDOUR_KEEP=DIR` keeps the sessions and exports in `DIR`, a new
or empty folder, to inspect. To build the newest Ardour into a folder (with
its build dependencies installed: on Ubuntu, enable `deb-src`, then run
`sudo apt-get build-dep ardour` and `sudo apt-get install libjpeg-dev`, which
Ardour's bundled toolkit needs), then run the test on the LV2 bundle and on
the VST3 bundle of a [VST3 build](build.md#vst3). Building takes 20 to 33
minutes on four cores; on a machine that starts empty, such as a cloud
session, add `--cache DIR` with a folder that outlives it: the build is kept
there as an archive, and the next `build` with the same release, prefix and
script unpacks it in seconds and prints the Ubuntu packages its programs
load (`runtime-packages.txt`) instead of building again (CI-136):

```sh
python3 tests/plugins/ardour_build.py build --prefix "$HOME/.cache/convolver-ardour"
PATH="$HOME/.cache/convolver-ardour/bin:$PATH" python3 tests/plugins/ardour_tests.py build/lv2/convolver.lv2 build/convolver-preset
PATH="$HOME/.cache/convolver-ardour/bin:$PATH" python3 tests/plugins/ardour_tests.py build-vst3/VST3/Release/Convolver.vst3 build-vst3/convolver-preset
```

### Jalv, headless

A job of the LV2 workflow plays every LV2 plug-in in Jalv, the LV2
reference host, whose host is its own code on lilv; Linux users run it to
play one plug-in on JACK or PipeWire without a DAW (HOST-23).
[`tests/lv2/jalv_tests.py`](../../tests/lv2/jalv_tests.py) starts a private
JACK server on its dummy driver (48 kHz, 1024 frames, no sound card) and,
for each case, Jalv's console on one layout. It gives Jalv the filter as a
user does, by typing `set filter "PATH"` at Jalv's prompt or as a preset
that `convolver-preset` made; given a path, it waits until the plug-in names
that file on its notify port (which it does only once the filter plays;
Jalv restores a preset before the plug-in starts); then it plays the input
from one JACK client while another records Jalv's outputs in the same
cycles, freewheeling so that a busy runner cannot drop a cycle. The
recording must match the oracle within 1e-5, with no offset other than the
Latency (Jalv does not compensate it) and silence after the filter's tail.

| Layouts | Cases |
| --- | --- |
| 1 in, 1 out; 2 in, 2 out; 2 in, 6 out | The mono, stereo and crossover first-use examples, by path, by path and as a preset; the stereo example as a preset at Latency 256 |
| 1 in, 2 out; 2 in, 4 out; 2 in, 8 out; 4 in, 4 out; 6 in, 6 out; 8 in, 8 out; 9 in, 9 out; 12 in, 12 out; 16 in, 16 out; Ambisonic 4, 9 and 16 | A filter the test writes, every output its own response from its own input plus another input at half gain, and the last output 1 ms late: 1 in, 2 out by path and as a preset; 2 in, 8 out, 4 in, 4 out and 12 in, 12 out as presets, which must name the case's own plug-in; the others by path, the Ambisonic plug-ins on their own URIs (`convolver-preset` chooses the discrete one), 6 in, 6 out at Gain −6 dB |

The job runs it twice, on Jalv's newest release built from its GitLab
sources with the newest releases of lilv and the libraries under it
(`resolve.py checkout --releases`; Ubuntu's lilv is too old for Jalv
1.10), and on Ubuntu's `jalv` package, which Ubuntu users run (1.8.0 on
Ubuntu 26.04). Jalv's known bugs are accepted only in the form they were
seen, and every run lists which it saw in its log and job summary; a fixed
one passes and says so, and anything else fails:

- **Control outputs:** Jalv's console shows `?` for Status and Reported
  latency (1.8.0 and 1.10.0); 1.10.0's JACK backend never reads control
  outputs, so it never learns the plug-in's latency either.
- **Control index:** Jalv looks a control port's value up by its port index
  in its list of controls, which holds only the control ports and then the
  properties (`get_port_control` in its `control.c`), so it shows one
  control's value as another's (1.8.0 and 1.10.0). Filter comes straight
  after the control ports there, so where a port's index equals their
  number, Jalv stores that port's value as the Filter path. If it is not 0,
  the next filter chosen makes Jalv free a pointer that was never
  allocated, and it crashes. Mix's default, 100, did that in 1 in, 2 out up
  to 1.6.19 and, once Filter Slot was added, in 2 in, 2 out in the
  overnight run of 30 December 2026. With the three ports added next, the
  clash falls on controls whose default is 0 and, in 2 in, 2 out and 1 in,
  2 out, on the meters, which are harmless only while Jalv does not read
  control outputs (above). This test accepts no crash and does not list
  this bug, and `lv2.adapter`, which pull requests run, fails when a
  control's default would set it off (TEST-42). A preset that changes such
  a control still can, such as Gain in 2 in, 6 out.
- **Latency in JACK:** Jalv sets the plug-in's latency on its inputs'
  capture range and outputs' playback range, the reverse of what JACK
  expects (1.6.8 and 1.8.0; 1.10.0 has the same callback but, never
  learning the latency, reports none).

The job runs only when the LV2 workflow is started by hand, which the
[overnight full CI](ci.md#overnight-full-ci) and the release tag runs do,
and on its Monday run; never for pull requests or pushes to `main` (jrp,
15 December 2026). The seventeen cases take about 12 seconds. A pull request that
changes the test builds nothing for it (`HOST_CHECKS` in
`scripts/ci_scope.py`); to check such a change before merging, start the
LV2 workflow by hand on the branch. To
run it locally on Ubuntu's Jalv, after a build with the LV2 plug-in:

```sh
sudo apt-get install --no-install-recommends jackd2 jalv
python3 tests/lv2/jalv_tests.py build/lv2/convolver.lv2 build/convolver-preset
```

`--jalv PATH` names another Jalv, such as one built from source; it needs
the JACK backend.

### Carla, headless

The same LV2 job, and a job of the VST3 workflow, then play the plug-in in
Carla, whose LV2 and VST3 hosts are its own code (HOST-23). Unlike Jalv, it
reads the plug-in's control outputs, and it keeps a project's file paths as
links in a folder of its own, which once broke a linked `.cfg` (CFG-5).
[`tests/plugins/carla_tests.py`](../../tests/plugins/carla_tests.py) loads
Carla's standalone library in-process through Carla's own Python module,
from Ubuntu's `carla` package (2.5.10 on Ubuntu 26.04, its newest release),
with one JACK client per plug-in on the same kind of private JACK server
([`jack_host.py`](../../tests/plugins/jack_host.py)). For each case it loads
a Carla project holding the filter, for LV2 the file's path and the
Latency, for VST3 the state of a preset from `convolver-preset` in the form
Carla saves a VST3 plug-in's state (JUCE's `VC2!` XML, base 64); checks
that Carla shows Status Active and the Latency; plays against the oracle
as the Jalv test does; then saves the project with Carla, empties the
engine, reopens the saved project and plays again.

| Format | Cases |
| --- | --- |
| LV2 | The mono, stereo and crossover first-use examples in their own layouts at Latency 0; the stereo example at Latency 256 |
| VST3 | The stereo and mono examples (Carla runs the plug-in at 2 in, 2 out, so mono plays on each channel, EDGE-3); the crossover, which plays silence there (below) |

Carla's limits are accepted only in the form seen, and each run lists them:
Carla tells JACK no latency for the plug-in, and Carla 2.5.10 runs a VST3
plug-in with 2 inputs and 2 outputs whatever JACK ports it shows (16 of
each for Convolver; it first offers a 63-channel input arrangement, which
the plug-in declines), so the crossover's VST3 preset plays silence and its
Status says why. The jobs run when the workflows are started by hand
(overnight and on release tags) and on their Monday runs, as the Jalv job
does. [`host_checks_tests.py`](../../tests/plugins/host_checks_tests.py)
checks the parts of both tests that need no host in pre-commit. To run it
locally, after builds with the LV2 and VST3 plug-ins:

```sh
sudo apt-get install --no-install-recommends jackd2 carla
python3 tests/plugins/carla_tests.py build/lv2/convolver.lv2 build/convolver-preset
python3 tests/plugins/carla_tests.py build-vst3/VST3/Release/Convolver.vst3 build-vst3/convolver-preset
```
