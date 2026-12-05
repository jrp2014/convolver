<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-14

## Fixed

- Plug-ins (ROBUST-14): a fault met while a chosen filter waits for the
  host to play it (Audacity's window before playback) is now signalled and
  shown as Fault, as Status already showed it; the log said "Load failed"
  instead. While a kept filter waits for audio settings that suit it, the
  log now says the status shows Waiting, not Load failed, instead of Fault.
  See [the plug-in log](../docs/develop/plugin-diagnostics.md).
- Plug-ins (ROBUST-14): a Gain or Mix value that is not a number, which an
  LV2 host or an Audio Unit host can send, is logged as what plays (0 dB,
  100% wet) rather than as "nan".
- Plug-ins (ROBUST-14): the VST3 plug-in saves its controller state through
  a host stream that takes fewer bytes per call than asked, as the SDK
  allows; it failed the save before. A save through a write that reports an
  error now fails, even when the write counts every byte; it passed before.
- Plug-ins (ROBUST-14): when two loads overlap on different host threads,
  the Audio Unit logs the refusal it made, not whatever the other load left.
- Plug-ins (ROBUST-14): the LV2 plug-in reads the host's maximum block
  length without assuming the host aligned it.
- Plug-ins (ROBUST-14): on macOS, pressing Copy Diagnostics twice keeps
  "Copied" for two seconds after the second press, as on Windows.
- Command line and plug-ins (ROBUST-14): a configuration beneath a folder
  that may not be searched, whether a file of that name is there or not,
  gets Convolver's own "cannot read this file" error, which says it cannot
  tell whether the file is there and to give the program access to the
  folder (on macOS, in System Settings) or check the permissions, not a bare
  file-system error ("cannot make canonical path") from `--filter` or
  `--validate`; so do an IR file a configuration names, an input, an FFTW
  wisdom file, a preset, a raw filter and a `--tune-fft` target there. An IR
  file or an input there was called missing.

## For contributors

- Code (ROBUST-14): the confirmed bugs of an external engineering audit of
  0.22.80, each checked against `main` first; the claims that did not hold
  are listed in the pull request. `HostFilter::failure_shown()` makes the
  same test as `host_status_value()`; `HostFaultReport` gains `waits`; the
  VST3 stream loop `transfer()` is shared by the processor and the
  controller; the Audio Unit's unused `Effect::error()` and
  `Effect::rejection_line()` are removed. The LV2 test host passes its
  maximum block length unaligned, so UBSan checks every LV2 test for it.

## Done

- [x] **ROBUST-14 — Fix the confirmed bugs of the 0.22.80 engineering
  audit.** 4 December 2026, from an external audit
  ([plug-in log](../docs/develop/plugin-diagnostics.md)).
