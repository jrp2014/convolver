<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Plug-in diagnostics

[Documentation index](../README.md) · [Plug-in adapter contract](plugin-contract.md) · [Tests](testing.md)

What every adapter records when a request fails or an instance plays
silence, and what the Status, the window's report and the Convolver log
say: the reasons kept on the control side and the words each surface
shows. The rest of the adapter contract, loading, settings, threads and
the formats' own notes, is in [the plug-in adapter contract](plugin-contract.md).

**In short:**

- Every failure in the state table (a refused request, a saved filter that
  failed to load, a filter that does not suit the host, a failed
  activation) is kept as a `HostFailure` on the control side: what failed,
  the request it belongs to, the outcome, and the message in its parts
  (`Advice`). Processing faults are counted separately.
- In VST3 and the Audio Unit a read-only Status parameter, the window's
  report and the Convolver log show it; in LV2 the status port gives its
  state as a value and the host's log carries the words.

Contents: [failure reasons](#failure-reasons) · [status and log](#status-and-log)

## Failure reasons

Added 22 October 2026 from jrp's
[release-readiness guidance](../review-2026-10/release-readiness-guidance-2026-10-22.md);
PLUG-8 implements it. Silence can be correct processing and still confuse the
user, so every failure in the [state table](plugin-contract.md#states-and-transitions) keeps a structured reason; where it
is shown is in [status and log](#status-and-log) (DIAG-1):

- **What failed:** a missing or unreadable filter file, unreadable or
  malformed state, a newer state version, the sample rate, the channel counts
  or layout, a filter too large to save (PLUG-12), preparation, or activation
  (DIAG-1's table, which predates the size check).
- **The request it belongs to:** where the filter came from (preset, saved
  state, file path), its rate and channel counts, and a request number, so a
  later request's success or failure is never confused with it.
- **The outcome:** a working filter kept, or silence.
- **The explanatory message,** written as the CLI writes its diagnostics: what
  failed, why, and what to change. It is kept in its parts (`Advice` in
  [`advice.hpp`](../../include/convolver/advice.hpp): problem, cause, fix,
  note), and each surface formats it where it leaves the library: the log's
  one line, the window's rows, the text `HostFilter::error()` gives a report
  or a test (DIAG-4). Exceptions keep the parts too (PLUG-39 step 5b:
  `detail::AdvisedError`, read with `detail::advice_of()` in
  [`portable/advice.hpp`](../../portable/advice.hpp)), with `what()` the
  same parts as text, one labelled line per part; nothing parses that text
  back. An adapter hands a failed start's exception to
  `HostFilter::fail_activation()`.
  Preparation and activation keep the problem in the headline and the cause,
  fix and note in their own fields. The record supplies a default cause or
  fix only when the exception leaves that field empty.

The reason lives on the control side (in `HostFilter` or beside it) and never
on the audio thread: the audio callback only plays what it was given. Every
adapter records a reason on every failure path, including activation and
worker completions, and clears it when a later request succeeds. Tests read it
through the adapter even where the format cannot display it yet. Notices that
are not failures use the same record unless PLUG-8 records why not.

Implemented 23 October 2026 by PLUG-8 (PR #46): `HostFailure` in
[`host.hpp`](../../include/convolver/host.hpp), returned by
`HostFilter::failure()`. A rejected request's reason stays until a later
request succeeds, across activations, so the "load failed" status does not
disappear when the host restarts the plug-in. A mismatch found at activation
belongs to the request that supplied the filter, comes first while it lasts,
and clears at the next activation that suits the filter. Restoring a saved
failed load is a successful request whose instance plays silence, so it keeps
a reason of its own kind (the original reason is not saved; the state format
is unchanged). The speaker-layout notice stays a separate record
(`HostFilter::notice()`, an `Advice` too): it never changes what plays, and it describes the
host as it is now rather than a request, so it is recomputed at every check
instead of being kept until a later request succeeds. Adapters log
`HostFilter::rejection()`, the newest request's own reason, when a load is
rejected, so a failure found at activation never hides why the new preset was
refused. A host format that the adapter refuses before any filter is
involved (an Audio Unit asked for different input and output sample rates)
is returned to the host as an error and logged, but not recorded: the unit
does not start, and no filter request failed.

## Status and log

For VST3, **Copy Diagnostics** also samples Bypass, Mix and Gain (DIAG-43).
The controller records the last `performEdit` and its result. The processor
counts valid Bypass points and one value per Gain or Mix queue when its
final point is usable. The Gain trace uses the Manual target in dB, even
when another mode sets the gain. The Settings line describes that mode.
A flush or a point at the block end can change the target
before the next audio segment. Each successful nonempty segment records
the targets passed to `HostProcessor`, even during a ramp. State restore
does not increment the parameter counts. These are independent observations
over the lifetime of each object, sampled while playback may continue.
They do not pair host automation with individual edits. The warning
compares the controller's current value with the last rendered target
(Mix rounded to whole percentages, Gain formatted as in the Manual box).
A host may have automated the control
since the last window edit. A difference before the next render can be
normal, especially with playback stopped. See
[reporting a problem](../use/report-a-problem.md).

Decided by jrp (DIAG-1, brought forward before the first
named-host smoke tests): adapters without a host log interface show why they
are silent or refused a load in two places, with the same words in every
format.

- **A read-only Status parameter** whose value is a `HostStatus` (Active, No
  filter, Load failed, Waiting for host, Audio fault, Bypassed, Mismatch,
  Silent;
  PLUG-22 renamed Playing to Active and added Bypassed as the last value, so
  saved automation of other parameters is unaffected; DOC-9 renamed Not
  checked yet to Waiting, the value unchanged; DIAG-28 renamed Waiting to
  Waiting for host and Fault to Audio fault, and added Mismatch as the last
  value for a kept filter that does not suit the host, which had shared
  Waiting; DIAG-40 added Silent as the last value for a filter that suits
  the host but whose outputs are silent, which had shown Active) and whose text for the current value
  is `host_status()`'s one line of at most 127 ASCII characters
  ([`host.hpp`](../../include/convolver/host.hpp)). The status follows
  `HostFilter::failure()`, so a refused replacement shows Load failed while
  the previous filter plays, as LV2's status port does. Before the host's
  configuration is known it is Waiting for host and names the filter's rate and
  channels ("waiting for audio settings from the host"). Adapters with [settings](plugin-contract.md#settings) pass them, so that the
  line says what is heard when no filter plays (jrp's review of 0.5.5): the
  input at the level Gain and Mix give it when no filter is loaded
  ([bypass](plugin-contract.md#bypass)).
  A kept filter that does not suit the host has no dry signal (PLUG-84,
  jrp, 6 December 2026), so it reads "Silent, waiting for …" at any Mix.
  While bypassed the line keeps a failure visible but describes what bypass
  plays, the untouched input where there is a dry signal, never silence or
  attenuation that is not happening (jrp, 20 November 2026, PLUG-36): a
  kept filter that does not suit the host reads "Silent, bypass too,
  waiting for 44100 Hz: the host runs at 48000 Hz." (PLUG-44, PLUG-84), and
  an instance with no filter reads "No filter. Bypass is on: audio passes
  unchanged." whatever Gain and Mix are. Where bypass plays silence the
  line says "Silent" as before: a failed load with no filter kept, a kept
  filter that does not suit the host, a filter without a dry signal
  ([bypass](plugin-contract.md#bypass)), a host with unequal counts,
  and an activation whose processor could not be built. The window's report
  says the same ("Bypass is on: the outputs are silent." for a kept filter
  that does not suit; `native.host` `status_lines`, `native.host_report`
  `cases`). Since
  PLUG-39 step 4 every other text follows bypass the same way, from
  `playing_words()`, `failure_consequence()` and `rejected_line()` in
  [`host_log.cpp`](../../portable/host_log.cpp): the start log line
  ("Bypass is on: the input plays unfiltered. Loaded: …"), a refused
  replacement (the log's "The previous filter is kept. Bypass is on: the
  input plays unfiltered."; the window's report names the kept filter
  instead, "The filter “room.cfg” is still selected. Bypass is on: …", from
  `kept_words()` in `host_report.cpp`, which says "keeps playing" only
  while the host runs the plug-in and, for a kept filter that does not
  suit the host, what it will play at, explaining the refused request
  first, PLUG-44), its log line ("the previous filter is kept (bypass is
  on)"), the report's fault explanation ("Bypass is on: the input plays
  unfiltered.") and VST3's line for restored state kept until the host
  suits it never say that the filter plays while bypass is on, and a list
  entry chosen for a wider bus "is used" rather than "plays". The start
  line's Settings part still names what the Gain mode would play. Before the
  host's configuration is known it cannot tell whether a dry signal will
  play, so it says "no filter plays". DIAG-10 adds what the window's report
  says about the settings, in short, after the line's own words: a Latency
  chosen but not in use yet ("Latency 1024 frames not in use yet.", from
  the latency the processor plays at, except after a load failure, a kept
  filter's wait or a fault, which say more; with no processor, as while
  the Audio Unit is uninitialized, the choice is selected for the next
  start, so it is never "not in use yet", although for a moment, until the
  Latency queue publishes it, the host may still read the previous
  latency, AU-19), and, with a filter, no gain at all ("Silent: the Gain mode has no gain for
  this filter.", or "The Gain mode has no gain for this filter: only the dry
  signal plays." where Mix's dry share plays, and nothing beyond Mix's own note at
  Mix 0%); the gain notes come before the speaker-label and Mix 0% notes,
  and the 127-character limit cuts what does not fit
  (`native.host_settings` `status_names_settings`, which also checks that
  a 3e38 tap has its estimate: a filter that fails its estimate has no
  bound either, FFT-5). With a filter that plays and Gain mode at Estimated or
  Clip-safe, the line ends with the gain that mode plays ("Estimated gain
  -7.3 dB.", PLUG-44), which hosts showing only their generic controls
  cannot see beside Gain; not where Mix lets only the dry signal through.
  VST3's `Processor::status()` passes the same latency as its
  report. The Status value does
  not change for these. The Audio Unit
  recomputes the line each time a host reads it, as Gain and Mix may have
  changed. The parameter is not automatable and is not part of the host
  state. VST3: parameter ID 1001 (Bypass is 1000), a list parameter with `kIsReadOnly`; the
  controller reads the line from the processor after every load, activation,
  pairing, `setupProcessing` and `setBusArrangements`, and asks the host to
  reread its parameters after a change outside host setup
  (`restartComponent(kParamValuesChanged)`, which hosts may ignore). Audio Unit: global parameter 1001, indexed, readable
  and not writable; the line is the current value's
  `kAudioUnitProperty_ParameterStringFromValue`, recomputed after every
  restore, initialization, cleanup and stream format change, and a
  parameter-change event is sent outside the control lock. A bypass switch
  (`kAudioUnitProperty_BypassEffect`) updates it at once when the control
  lock is free. The setter never waits for the lock: when another call
  holds it, the Latency work's serial queue updates the Status once the
  lock is free, so a host that reads it straight after setting bypass may
  see the old value until the call holding the lock or the Latency work
  updates it. The setter wakes that work with its own bit of the dispatch
  source's data, and such a run only updates the Status: it does not
  retry a Latency that could not be built (AU-16; [calls that do not wait
  for the control lock](plugin-contract.md#calls-that-do-not-wait-for-the-control-lock)).
  The line is built when read, from the diagnostics snapshot and the Gain,
  Mix and bypass set then (PLUG-39 step 4a). Host writes to it
  are ignored, and the value `AUBase::SaveState` writes with the other
  parameters is ignored on restore. When the log file cannot be written
  (`host_log_written()` is false), the text says so instead of pointing to it.
- **The editor report** (PLUG-9, [`host_report.hpp`](../../portable/host_report.hpp)):
  for a window and its Copy diagnostics, `host_report()` gathers the status
  and its line (`host_status()`), DIAG-2's message in parts (the problem as a
  sentence, what plays (`failure_consequence()` or `playing_words()`), the
  cause, the fix, a note, and the window's action, "choose filter" or "copy
  diagnostics"), taken from the failure's or notice's parts as they are
  (DIAG-4), and all of it as one explanation text with `Cause:`, `Fix:`
  and `Note:` lines ([`advice.hpp`](../../portable/advice.hpp)); then
  the filter's name for the heading (the file's name with its extension;
  after a restore the name saved with the project, `HostRequest::name` in
  the Audio Unit, or VST3's controller state (which a `.vstpreset` made by
  `convolver-preset` also holds, PLUG-31), or "Saved filter (no name)" without
  one, which claims no origin the host did not give; PLUG-22, PLUG-31.
  One rule in `HostFilter` (`offer_name()`, PLUG-39 step 4) shows a name
  only while its filter plays: VST3 offers the controller state's name
  with the filter identity saved beside it (`HostFilter::filter_identity()`,
  a hash of every stored value, found once when the filter is accepted),
  which state naming nothing takes when its identity matches, in whichever
  order the host sends the two; an accepted file's own name is offered the
  same way; and state of the filter that already plays keeps the name it
  shows. A host sends a refused preset's controller state as well, and
  that never renames the playing filter. The report's `filter saved name`
  is the playing filter's name, which `Controller::getState` saves) and a
  note when
  the newest request was
  refused, the filter's own values for under its name (rate, channels,
  length and taps, speakers; PLUG-22), the Audio facts as short labelled
  values (`HostFact`: host sample rate, host channels, routing, ring-out,
  loudest peak from `HostFilter::filter_peak()`, host block size; each with a
  short note, a problem flag for what does not match, and help text), the
  settings in words, and reference lines: the filter file and request,
  each output's routes (PLUG-51), `execution_line()` and the log.
  The report counts input terms before expanding a mix for an output
  (DIAG-36), so even a path with thousands of repeated input and output
  routes gives [bounded detail](../use/plugin-window.md).
  Everything a window says about the
  filter and the audio comes from here, so the VST3 windows (VST3-11 to
  VST3-13) show the same; the control labels, hints and tooltips are the
  view's own. Messages passed to `HostFilter::reject()` and the other
  failure records use the same parts; the adapters log them on one line
  (`advice_line()`), so `host_log()` and the LV2 log only join any other
  lines with " / ".
  `encode_report()` in
  [`host_report_codec.hpp`](../../portable/host_report_codec.hpp) gives the
  whole report as bytes for a format's transport, which `decode_report()`
  reads back whole or not at all (PLUG-39 step 5: one codec, so no window
  parses text lines back). In
  [`host_report_text.hpp`](../../portable/host_report_text.hpp),
  `report_text()` gives it as plain text, and `diagnostics_text()` adds the
  output meters (`meters_text()`, PLUG-10, below) and
  this instance's recent log lines (`host_log_recent()`, at most the last
  64 KiB of the file). Built on the control side; reading the log happens
  only when diagnostics are asked for. Audio Unit (AU-6): global custom
  properties 64000 (`encode_report()`'s bytes as a `CFData`) and 64001
  (the diagnostics text as a `CFString`), read-only, values released by the
  caller; for the window's Output section (PLUG-10) 64004
  (`encode_meters()`'s bytes as a `CFData`, empty while no processor plays;
  an error while a load or Latency change holds the unit) and 64005
  (write-only: Clear Peaks); for the window's Response tab (EDGE-2) 64006
  (read-only `CFData`: Response state), 64007 (read-only `CFData`: computed
  Response payload) and 64008 (write-only: cancel an in-flight Response
  computation); and 64009 (write-only: reload the last file loaded in this
  session); for output settings, alignment and two-filter comparison (EDGE-20,
  EDGE-4) 64010 (write-only: edit output settings), 64011 (write-only: edit
  comparison settings), 64012 (write-only: switch or manage the compared
  filter), 64013 (write-only: save an aligned `.cfg` copy), 64014 (write-only:
  follow a file for Auto-Reload) and 64015 (read-only `CFData`: Response
  payload for the compared filter); and, for stepping (EDGE-19), 64016
  (write-only: load the next filter in the folder of the one that plays, or
  the first that suits in the folder whose path is given) and 64017 (the
  previous one); and 64018 (write-only: Gain, Manual and Match loudness in
  one step, EDGE-14), with a property-change notification for 64000 wherever the Status
  parameter's event is sent. They are internal between the unit and its own
  window, which ship together, so they are not permanent identities.
  Audio Unit listeners (AU-17): the unit's own notifications of the
  latency, the tail, 64000, and those of a file chosen in the window
  (AU-21) reach the host's property listeners on the main thread. AUBase keeps its listeners in a vector without a lock, which
  hosts change on their main thread, so a notice raised on any other thread
  (the Latency queue, or a host call such as a restore, `Initialize` or a
  format change made off the main thread) is handed to the main queue
  through a `DISPATCH_SOURCE_TYPE_DATA_OR` source, as the JUCE Audio Unit
  wrapper does, instead of reaching listeners during that call. Notices
  posted before the main thread runs coalesce, and one still pending when
  the unit closes is dropped. A host whose main thread never runs its run
  loop is not told of those changes, and reads the latency, the tail and
  the present preset when it asks for them; each instance it opens then
  keeps a small record and a dispatch source until the process ends. A file
  is chosen by setting custom property 64002, which the window does on the
  main thread but an out-of-process host may pass on from another thread.
  Its notices, `ClassInfo`, `PresentPreset` and AUBase's own notice that
  64002 was set (which `Effect::PropertyChanged` intercepts), are told at
  once on the main thread and handed over otherwise. The Audio Unit SDK's
  notices for a host's calls to its standard properties, such as a stream
  format, are still sent on the calling thread.
  `kAudioUnitProperty_CocoaUI` names the window's factory class in this
  image's own component bundle; the factory and view class names carry the
  version. Unlike the archived editor plan's rule that the window copies reports
  pushed to it ([threads](../archive/plans/2026-10-24-plugin-editor.md#threads),
  rule 2), the AU window reads 64000 itself, as Audio Unit views do: twice a
  second while its window is on screen, on the main thread, after 64003, a
  count (a `CFNumber`, `SInt64`) that moves whenever the report may have changed, and only
  when that count moved (PERF-64). A read of either takes the unit's
  control lock when the lock is free and works from a snapshot of the
  unit's state, which it keeps; while a load holds the lock (a state
  restore or a chosen file, preparing its filter), a read uses that
  snapshot at once instead of waiting; the window's next timed read shows the result. Only a read
  before any other waits. This keeps the window prompt while the host
  restores a state on another thread; a file chosen in the window is
  loaded on the main thread itself, so the window waits for it. Property 64002 (read and write, a `CFString`)
  loads a filter file chosen in the window: the unit reads it with
  `read_chosen_file()` ([`chosen_file.cpp`](../../portable/chosen_file.cpp)):
  a filter file through `read_filter_file()`
  ([`filter_file.hpp`](../../portable/filter_file.hpp), the step
  `convolver-preset` uses) and macOS's AudioToolbox rather than libsndfile
  ([`audio_toolbox.cpp`](../../portable/audio_toolbox.cpp)), for its current
  rate and channels, or a Convolver `.vstpreset` through the reader
  `convolver-preset` uses for one (PLUG-26, `presets::read_vst3_preset_file()`),
  then
  installs it through the same `HostFilter::load` as a state restore, with
  `HostRequest{HostFilterSource::file, path}`, so the failure rules,
  replacement and saving are unchanged and the saved state is the one the
  tool writes. A chosen `.vstpreset` that holds settings also sets Gain, Mix
  and Latency, as a restored state's do (applied once the filter is
  accepted, the Latency at once, and parameter listeners told); one without
  them (from `convolver-preset`, or saved at the default settings before
  PLUG-35 made the state record them) leaves them; one saved at the defaults
  since then sets them back to the defaults. Setting it returns an error when the file was not loaded;
  reading it gives the path of this session's accepted file load. The file
  is read outside the control lock, on the thread that set the property
  (the host's main thread for the window); preparing the filter runs under
  the lock there, as a restore does. A file load, accepted or refused,
  also sends a `ClassInfo` change notification, since the saved state
  changes either way, for hosts that mark the project changed from it. An
  accepted file also becomes the present preset, a user preset (number -1)
  named after the file, with a `PresentPreset` change notification:
  GarageBand 10.4.14 marks the project changed from that, not from
  `ClassInfo` alone. While faults
  go on, a read takes them in (and logs them) at most every 10 seconds, once
  Render's Audio fault is explained.
- **The Convolver log** (`host_log()` in
  [`host_log.hpp`](../../portable/host_log.hpp)): one dated line per accepted
  load (`accepted_line()`, worded the same by the VST3 plug-in and the Audio
  Unit, PLUG-62: what was loaded, the settings a chosen preset or restored
  state brought, for a kept filter that does not suit the host what plays
  meanwhile and why, and whether the host may still change its
  configuration), start (`started_line()`: rate, channels, block size
  and what plays, with the failure or the filter's notice (`filter_notice()`:
  a filter that plays as silence, or the speaker notice) in full, and what Gain
  and Mix let through when no filter is heard) and rejection
  (`HostFilter::rejection()`'s message), tagged with the version, format,
  instance number and host program. An instance skips a line identical to the
  one it wrote last, as hosts restart plug-ins often; the Audio Unit also
  compares failure lines without their request number or preparation time,
  as GarageBand restores one preset several times in a row (accepted loads
  are always logged). The line after an accepted load (`accepted_line()`)
  ends with `load_time_sentence()` (PERF-16): `HostFilter::load()`'s own
  stages from `HostFilter::load_times()`, the checks, the gain figures and
  building and publishing the playback, timed on the calling thread with the
  steady clock, never on the audio path. Reading the file or decoding the
  state comes before `load()` and is not in it. Adapters write the file
  outside their control lock. On macOS the lines also go to the unified log.
  Control thread only. Loads and rejections are numbered by request
  (`loaded_line()`, `rejected_line()`: `Request 3: ...`), every line names the
  process ID, and the process's first line is `execution_line()`: version,
  FFT backend and its version, CPU kernels, the format SDK the adapter was
  built with (`set_host_log_sdk()`, from the build's `CONVOLVER_SDK_DESCRIPTION`;
  [supporting libraries](build.md#supporting-libraries)), process and host
  program. A line
  the file does not take goes to standard error (and `OutputDebugString` on
  Windows), after one line saying why, and `host_log_written()` turns false;
  the file gets the execution line with its first written line. An empty
  `CONVOLVER_LOG` turns the file off on purpose and is not a failure. Locations are in the
  [user guide](../use/plugin-status.md#the-convolver-log); tests point
  `CONVOLVER_LOG` into the build folder. Host requests the plug-in refuses
  are logged with the reason, as the host only gets an error code: VST3's
  `setupProcessing` (a rate that is not finite or outside 1 to 768000 Hz,
  block size, sample size) and `setBusArrangements`
  (only an instance's first declined layout, as hosts offer one after another,
  worded as an offer Convolver declined rather than a failure, since REAPER
  offers every instance 64 channels each way first),
  and LV2's `instantiate` (through the host's `log:log`, on standard error
  without it). LV2's later lines start `Convolver LV2 #N:`, N counting the
  instances in the process, as the window titles of VST3 and the Audio Unit
  do (DIAG-30); the refusal in `instantiate` keeps `Convolver:`. A failed
  save (`getState`, `SaveState`, LV2 `save` when the filter itself was not
  stored) logs `save_failure_message`.
- **Processing faults** (jrp's review of 24 October 2026). `HostProcessor`
  counts, per `process()` call and without locking or allocating, rejected
  input (nonfinite or out-of-range samples, played as silence), output
  overflow (extreme but finite input or filter values: those samples are
  silenced and the filter restarts) and invalid calls (more frames or
  channels than set up: refused; only the Audio Unit reaches this, as the
  VST3 adapter refuses such calls itself and LV2's are split to fit). `HostProcessor::faults()` reads the counts
  from any thread. On the control side, `HostFilter::observe()` takes them and
  returns the new ones, which adapters log with `fault_message()`;
  `HostFilter::faults()` keeps them until an accepted load or `activate()`,
  and `host_status()` shows them as Audio fault unless a load failure is shown.
  An activation is recorded only once its processor will play (ROBUST-8):
  `HostFilter::activation()` finds what to play and why, and changes
  nothing. Every adapter starts its processor, at a host start and for a
  new Latency, with `HostFilter::start()` (PLUG-61), which builds the
  processor from it, sets its bypass, resets it, and only then calls
  `activate()`, which cannot fail, and holds the processor's fault signal
  while a failure is shown; handing it to the audio thread cannot fail
  either. A new Latency whose processor cannot be built
  (memory runs out) leaves the fault count, the filter's notice and the
  reason a kept filter plays silence as they were, for the processor that
  keeps playing. A host start whose processor cannot be built records that
  failure instead (`fail_activation()`), with the count started again, as
  no processor plays on.
  The report keeps the status value when it was observed (PLUG-86), so
  while one is shown it says so (`held()`), and its log text says that the
  status shows Load failed instead of Audio fault, or Mismatch while a kept
  filter waits for audio settings that suit it (`waits()`). A chosen filter
  awaiting validation (PLUG-27) shows no failure from its start, so that
  start holds nothing: `failure_shown()` reads `host_status_value()`
  itself, and `confirm()`, given the processor, holds the signal again, as
  confirming can show the wait.
  One baseline serves both sides (jrp's review of 0.4.43): an adapter passes
  its `HostProcessor` to `HostFilter::load()`, which, when it accepts the
  filter, takes one snapshot of the counts (`HostProcessor::clear_faults()`)
  as both the audio thread's new baseline and the point `observe()` counts
  from. Faults from before the snapshot, the preparation window included, are
  still returned by the next `observe()`, but no longer shown as Audio fault. That
  report sets `changed`, and its log text says the faults were met around a
  filter change and that the status shows only those after it; they are not
  divided between the two filters (DIAG-3, jrp's simplification review of
  5 November 2026: exact attribution near a replacement does not change the
  audio), and the audio thread signals only faults after it
  (`faults_since_clear()`, `fault_to_signal()`, `fault_signalled()`, once per
  baseline). The audio thread never publishes Audio fault over Load failed:
  each `HostFilter` call that can change what is shown and is given the
  processor that plays sets `hold_fault_signal(failure_shown())` itself (an
  accepted load before the snapshot, `start()`, `fail_request()` after any
  refusal, `confirm()` and `fail_activation()`), so no adapter passes it by
  hand (PLUG-86); LV2's status port puts Load failed and Mismatch first itself. When an
  empty instance's first load fails, the processor that plays is silenced
  with `HostProcessor::silence()` (ROBUST-3), by
  `HostFilter::fail_request()`, which every adapter calls with that
  processor after any request that failed (PLUG-39 step 1b), rather than
  a new activation, which would restart the fault count; it neither allocates
  nor fails, so the silence holds even when memory has run out. A first
  load that runs out of memory before its failure is recorded still fails
  (ROBUST-7): `HostFilter` marks the instance failed (`fail_request()`)
  before it allocates anything for the record, which then keeps the kind
  and request number but may lack the message (`failure_message()` gives
  general advice instead, from a constant built when the library loads, so
  that choosing the message needs no memory; VST3-20) or the path. The
  adapters' call to `fail_request()` covers a request that throws before `HostFilter`
  records it too: VST3 in
  `refused()`, the Audio Unit in `fail_unrecorded()`, and LV2 in
  `restore()`, `work()` and `record_dropped()`. The allocation-starvation
  lifecycle tests cover restored state on all three formats; the
  file-loading paths are checked by review only. The audio
  thread shows a new fault at once without logging: VST3 writes Audio fault to the
  Status parameter as an output parameter change, and when the host passes it
  to the controller (`setParamNormalized`), the controller asks the
  processor, which explains; it also explains on
  `getState`, `setState` and `setActive` (not `setProcessing`, which hosts
  may call on the audio thread). Each episode is logged, even if its text
  repeats the last line; any other line is left out when it repeats the
  line logged last, and a problem also when it repeats it under another
  request number, as GarageBand restoring one preset five times showed
  (`HostLines`, in both formats since ROBUST-19). A line that cannot be built
  because memory ran out is dropped, without a try block at each call. The
  Audio Unit's
  Render sets the parameter's value, and the next request for its text, save,
  restore, initialization or cleanup explains. LV2 shows Audio fault on its status
  port in the same `run()` and schedules a fault report (worker request
  generation 0, never answered; one at a time, and only for faults no
  report covered yet), whose `work()` logs through `log:log`; without
  a worker, the next save, restore, activation or deactivation does.

- **Output meters** (PLUG-10). `HostProcessor::process()` measures each
  output on the samples it writes, bypass and Mix included (an output the
  host gives no buffer for counts as silence): the largest
  magnitude since the meters were reset (the peak hold), the samples whose
  magnitude is above 1 (over full scale), and a level that falls by
  `output_meter_fall_db` (20 dB) a second, as a peak meter does. Only the
  audio thread writes them, once a chunk, inside a sequence lock, so
  `meters()` on the control side retries a read that overlapped a write and
  every reading is of one moment; `reset_meters()` only asks, from any
  thread without a lock, and the audio thread starts the peaks, counts and
  frames afresh at its next chunk (until then readers show them as reset,
  so a reset while the host is stopped shows at once). Nothing on the
  audio thread allocates or locks (`native.host` `output_meters`, which
  also compares the peaks and counts with the double-precision oracle, and
  `meters_reset_while_playing`, which resets and reads against a playing
  thread; Codex review, 12 December 2026). `output_level()` and
  `output_overs()` give LV2's ports their totals on the audio thread. An
  accepted `HostFilter::load()` resets them with the fault baseline, and a
  new processor (a host start, a new Latency) starts at zero. While the new
  filter waits they show the old one, and they start again when the new one
  is first heard (EDGE-4), its crossfade included. The window
  reads them at each refresh, apart from the report, which seldom changes:
  `view::OutputMeterReader` words them for both windows and takes a frame
  count that has not moved for `meter_stop_ms` (a second) as a host no
  longer calling the plug-in, which then shows no audio now; an output
  shows audio now only once it has played since the last reset. VST3's controller reads them
  through the processor (`ProcessorLink::meters()`, `reset_meters()`), the
  Audio Unit's window through properties 64004 and 64005 (a Clear Peaks
  refused while a load holds the unit is asked again at each refresh), and Copy
  Diagnostics lists every output (`meters_text()`; the Audio Unit's says
  they were not read when a load held its lock). LV2 writes the loudest
  level in dBFS and the total over full scale to its `output_peak` and
  `overs` ports at every `run()` when connected: they are
  `lv2:connectionOptional`, as ports added under existing URIs must be,
  with the `lv2:minorVersion` step of release 1.3.0 (jrp, 11 and 12
  December 2026).

- **Processing time** (EDGE-23, jrp's design of 12 December 2026). VST3's
  `process()` reads the monotonic clock (`std::chrono::steady_clock`) at
  its start and end, the Audio Unit's `Render()` after `PullInput()`
  returns (which runs the host's graph before the unit, not Convolver) and
  at its end: two clock reads a callback, and no other system call. The
  adapter passes the time and the frames to
  `HostProcessor::count_time()`, which adds them to atomics only the audio
  thread writes (calls, total, longest, overruns, frames), inside a
  sequence lock of their own (`timing_writes`, as the meters' is) so that
  `meters()` reads every figure of one moment (jrp's audit, 17 December
  2026; `native.host` `processing_time_while_playing` reads them while
  another thread counts and Clear Peaks resets them); a call is an overrun when it takes longer
  than the time of the processor's largest block (VST3's
  `maxSamplesPerBlock`, the Audio Unit's maximum frames per slice), so the
  small piece of a block the host split is judged by the whole block's
  time. A call with no frames is not timed, and VST3 reads no clock for it
  or for an offline call; an offline render (VST3's
  `kOffline` and `kPrefetch` modes, the Audio Unit's `kAudioUnitProperty_OfflineRender`)
  only sets a flag through `offline_call()`. They reset with the meters'
  generation: Clear Peaks and an accepted load ask, and the next call
  starts them afresh; until then `meters()` gives them as reset; a new
  processor starts at zero. `meters()` carries them in
  `HostMeters::processing` (in the Audio Unit's meters property, encoding
  2). `processing_time_lines()`
  words them as short labelled lines with their explanation under them
  (jrp's review of PR 697) for Technical details
  (`view::technical_details()`, before the Software line, changed at most
  every `processing_time_ms`, 2 seconds, by `OutputMeterReader`, so the
  window's report stays cached; each window remembers the lines it shows,
  holds new ones while the reader has a selection in the details and
  shows them at the next refresh without one, even after playback stops,
  and keeps the place the reader scrolled to) and Copy Diagnostics
  (`meters_text()`). LV2 does not measure them: it has
  no window and no offline flag. The cost, measured on 17 December 2026 on
  the Linux cloud VM (Release, FFTW, a scratch loop alternating runs of
  4096 timed and untimed `HostProcessor::process()` calls of 16, 32 and 64
  frames, stereo 4096- and 65,536-tap filters): two clock reads and
  `count_time()` take about 47 ns a callback, 0.014% of the 333 µs a
  16-frame block allows at 48 kHz; the callbacks' means differed by −3.9%
  to +8.7% (mostly 2 to 5%, run-to-run noise of the same size), against
  1.0 to 6.2 µs callbacks. Not measured on macOS or Windows.
  Tests: `native.host` `processing_time`,
  `native.host_report` `processing_time_words`, `native.window_model`,
  `vst3.adapter` `report_and_files` (split blocks, a call with no frames,
  offline, Clear Peaks, against a clock read outside the call) and
  `au.adapter` `meters_property` (the input's time excluded, the offline
  property).

LV2 keeps its own routes (the `status` port, whose values are Active, No
filter, Load failed, Loading, Audio fault and Mismatch, and `log:log`) and does not write
the file. An editor (HOST-2) would show the same text.

VST3's controller reaches the processor of its own instance directly
(VST3-26, [`link.hpp`](../../plugins/vst3/link.hpp)). The factory does not
mark the processor distributable, so the SDK requires a host to keep both
halves in one process. The processor registers a `Bridge` under a random
key. Each time the controller connects, it starts unpaired, numbers the
connection and asks for the key (`ConvolverPairRequest`, with the number);
the processor answers with its key and that number in a `ConvolverPair`
message, from `notify()`, or from its own `connect()` if the request came
before it was connected. Each time the processor connects it also sends
`ConvolverPairAsk`, which carries nothing, and the controller asks again for
its current connection, so a host that dropped the request still pairs.
Pairing therefore works in either order and through a proxy that delivers
later, but needs the host to deliver messages in both directions, as the
SDK's connection proxy does. The controller pairs only with an answer that
carries its current connection's number, and with none while disconnected
(VST3-27): a host that delivers late may pass on an earlier processor's
answer after it connected the controller to another, and that processor's
key stays valid while it lives, so a key alone would send the next Latency,
Gain mode or chosen file to the wrong instance. A key that finds nothing
(another process, a closed processor) leaves the controller unpaired: it
shows the host's values, reports nothing and loads nothing. A pairing
answer that arrives off the UI thread only pairs; the rest (the name and
choices the processor has not had, then a read that takes the processor's
Gain, Mix and Bypass, keeping automation the host set while unpaired
after the processor's last restore) waits for the next call there, a
restore of the controller's state included, but not one made inside
`restartComponent` (VST3-32). That call finishes the pairing before it
takes a restore that also arrived on another thread. Each pairing starts afresh: what the controller learned from a
processor (its generation, the latency the host was told, what a read
left untold) is not carried to the next, so a controller moved to another
processor only records that one's latency, which the host reads when it
activates it. The processor detaches the `Bridge` when
it terminates, waiting for a call in progress; later calls refuse. Messages
carry no settings and no answers, so one delivered late has nothing stale
in it:

- After a host call that may change what the controller shows (a restore,
  an activation, `setupProcessing`, `setBusArrangements`, a save that
  explained faults), the processor marks the `Bridge` and sends
  `ConvolverLifecycle` for bus setup, processing setup and activation or
  deactivation, and `ConvolverChanged` otherwise, outside its control lock.
  During setup the controller updates Status without asking the host to
  reload parameters, unless the host has read Status (its value or its
  text) and so keeps a copy that the new Status leaves out of date: then
  the lifecycle message, on the UI thread, asks once (VST3-42). Carla
  2.5.10's JUCE host keeps such a copy and refreshes it only on a reload.
  A restart during setup can re-enter a host still building its instance
  (Qtractor 1.5.11, HOST-24), which reads no read-only parameter and so is
  never asked. A reload can undo automation in a JUCE host
  ([why, and why it stays](plugin-testing.md#pluginval-in-a-random-order), VST3-54).
  A delayed reload of Status can overwrite a host edit, so a
  lifecycle change that the controller finds at a later call (a message
  that arrived off the UI thread) still asks nothing for Status. Pending
  edits to other values and latency changes still reach the host at the
  next UI refresh that can request a restart (HOST-24).
  The controller reads the
  processor again (`PairView`: the editor report, which holds the Status
  line, the log tag, the settings, Bypass, a generation and the latency) at
  that message when it arrives on the UI thread (the thread that
  initialized the controller, as the SDK requires), otherwise at its next
  call there. Every host callback therefore comes on the UI thread, also
  when an offline render restores the processor on its own thread. The
  controller's own state also changes only there (VST3-29): a restore
  the host makes on another thread waits, and the next call from the host
  on the UI thread that uses the controller's state (a parameter read or
  edit, a message, the window, a state save or restore) takes it first.
  On either thread the controller reads only what a restored state says
  before its filter, the settings and bypass, and reads the filter past
  without decoding it (PLUG-58, `read_state_header()`): checking the
  filter is the processor's, so a state whose filter is damaged but whose
  start is sound gives the controller its settings, while the processor
  refuses it: an unpaired controller shows them, and one restored off the
  UI thread keeps them pending in case its processor goes before the next
  call there. A state cut short is refused.
  An unpaired controller then shows the state's values, so a pairing
  answer that arrives next finds the pending Latency or Gain mode and the
  host's Gain, Mix and Bypass edits replaced, as a restore on the UI
  thread leaves them. A paired one reads the processor at the next of
  those calls, a parameter read included (VST3-31: the host reads the
  restored values straight after its restore). A parameter read asks the
  host for nothing, as a restart inside it must not happen: the request
  to read the parameters again and a new Latency are made at the next
  call that may make them (a parameter edit, the
  processor's `ConvolverChanged`, the window, a state save). A host
  that initialized the controller on another thread would see the
  parameters and the window stop following the processor. The controller
  never calls `restartComponent` inside another: Ardour 8 and 9 read the
  parameters inside it and pass changed values back to
  `setParamNormalized`, and a second call there waits forever, so flags
  asked for meanwhile are sent once the first returns. Ardour holds those
  values as float, so the controller compares Latency and Gain mode by
  their entry, not their exact value. `float_host` covers the comparison
  in the refresh; the deferral and the comparison in `setParamNormalized`
  are defence that no known host reaches yet. Before a window load and a
  report the controller reads what the processor changed, since VST3-17's
  edit, which a host without `setDirty` hands back, carries the Latency
  it shows. The controller keeps the report
  under its own lock, derives the Status parameter, its text and the
  window's content from it, and asks the host to reread the parameters
  only when one changed; Copy diagnostics joins the report's text with the
  recent log lines (`diagnostics_text()`).
- A window reading the report (`Controller::report()`) reads the processor
  each time, since Gain and Mix change in `process()`, which says nothing,
  and first asks it to explain faults at most every 10 seconds, as the
  Audio Unit does.
- A chosen file goes to the processor as a call (`load_chosen()`), which
  reads it with `read_chosen_file()` for the current rate and channels
  (macOS AudioToolbox, as the Audio Unit reads; libsndfile on Windows and
  Linux; builds with no reader refuse it with a reason) and installs it as
  `setState` does, or records the refusal, and returns whether it was
  accepted. PLUG-26: a chosen Convolver `.vstpreset` is read as
  `convolver-preset` reads it, and when it holds settings its Gain, Mix and
  Latency apply with its filter (its bypass flag does not: the host's
  Bypass stays); the answer then carries them, and the controller reports
  each one that changes to the host as an edit (`beginEdit`, `performEdit`,
  `endEdit`), so the host's parameters and saved project agree with what
  plays, then asks for a latency restart when the latency changed. They are
  three separate gestures: a host writing automation records them, which
  its own preset menu never does, and undoing one in the host changes that
  setting back, not the filter. The host hands Gain and Mix back in
  `process()` with the values the processor already has, and Latency to
  `setParamNormalized` as no change. A preset without settings leaves them;
  one holding the defaults reports any that change (PLUG-35).
  The controller then calls
  `setDirty(true)` for an accepted file, so the host marks the project
  changed. When `setDirty` does not succeed (a host without
  `IComponentHandler2`, such as Audacity 4.0.2), the controller instead
  reports one edit of Latency that keeps its value (`beginEdit`,
  `performEdit` with the current value, `endEdit`), so that such a host
  stores the new state (VST3-17; the Audacity reasoning is in its
  [archived TODO text](../archive/todo/2026-11-20-open-item-history.md),
  and jrp's [Audacity pass](../archive/reviews/2026-11-21-vst3-17-audacity-pass.md)
  confirms it), unless a chosen preset's settings were already reported as
  edits. Latency is used because it is not automatable and `process()`
  ignores it (the controller gives a new Latency to the processor only when
  the value changes), so neither the sound nor Gain, Mix or automation
  change. It is a narrow fix: a host whose `setDirty` succeeds sees nothing
  new, and the general fix is the host implementing `IComponentHandler2`.
  Reading happens on the window's thread, never in `process()`.
- Until VST3-26 the two halves exchanged eight kinds of message, each
  carrying settings or an answer, which a host could deliver late
  (VST3-15) or between the two calls of a restore; each fix for an answer
  overtaken by a later action (VST3-18, VST3-19 and the window-preset cases
  of pull request #281) added
  bookkeeping. JUCE's VST3 wrapper also lets its controller use the
  processor directly, and Steinberg's simplest example is a single object.
