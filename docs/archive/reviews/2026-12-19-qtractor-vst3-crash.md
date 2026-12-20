<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Qtractor 1.5.11 crash on inserting the VST3 plug-in, 19 December 2026

> **Dated record.** jrp's host test of a source build of 1.4.14
> (`d4ea55e`) in Qtractor 1.5.11 on Ubuntu 26.04.1 (ARM64), and how its
> crash traces were read. jrp's retry with the HOST-24 branch is under
> [Outcome](#outcome), and a check of Qtractor 1.7.1 the next day under
> [Qtractor 1.7.1](#qtractor-171-20-december-2026).

## What jrp saw

Adding Convolver's VST3 plug-in to the Master bus from Qtractor's mixer
closed Qtractor. Two generated sessions, one with no filter state and one
with state, crashed the same way (SIGSEGV). Their backtraces, taken with a
signal handler, show the same frames: Qtractor at `+0x2d9a7c` and
`+0x2d9c3c`, above Convolver's `Controller::restart(int)`, reached from
`Controller::notify` through `Processor::signal_change()` at the end of
`Processor::setActive`. The LV2 plug-in in the same Qtractor passed.

## Reading the traces

The Qtractor addresses were resolved with Ubuntu's debug symbols for the
same build, `qtractor-dbgsym 1.5.11-1build1` (arm64), against Qtractor
1.5.11's source:

| Frame | Function | Source |
| --- | --- | --- |
| `+0x2d9a7c` | `qtractorPlugin::type()`, inlined into `qtractorVst3Plugin::Impl::getState()` | `qtractorVst3Plugin.cpp:2802` |
| `+0x2d9c3c` | `qtractorVst3Plugin::Handler::restartComponent()` | `qtractorVst3Plugin.cpp:1877` |
| `+0x25572c` | `qtractorVst3Plugin::qtractorVst3Plugin()` | `qtractorVst3Plugin.cpp:2993`, `m_pImpl(new Impl(this))` |

Qtractor's `Impl` constructor sets the controller's component handler and
then calls `component->setActive(true)`, before the `qtractorVst3Plugin`
that owns it has stored the new `Impl`. Convolver's processor tells its
controller that its status changed, and the controller asks the host to
read the parameters again (`restartComponent(kParamValuesChanged)`), as the
SDK allows on the UI thread. Qtractor 1.5.11's handler answers any restart
by reading the plug-in's state through `m_pPlugin->impl()`, which is still
null there, so `getState()` reads through a null pointer.

Qtractor 1.6.3's change log lists "make sure initialization and setup
are done in correct order" and connects processor and controller through
proxies, and 1.7.0's handler acts only on `kReloadComponent`, which
Convolver never sends. No later Qtractor was tried.

## Outcome

The fault is in Qtractor's order of construction: the restart request is
legal. HOST-24 (PR #724) still stops Convolver from asking a host to
restart while the host is setting the plug-in up (activation, processing
settings, buses). The host can read Status on its next query without
being called back during construction. jrp's retry of that branch in
Qtractor 1.5.11 on the same machine, the same day, inserted the VST3
plug-in, restored both sessions and played the filter as expected. The
[host notes](../../use/plugin-hosts.md#qtractor) record it.

## Qtractor 1.7.1, 20 December 2026

A correction and a later check, made for VST3-42 (PR #729).

**The handler change came in 1.6.5, not 1.7.0.** Comparing each release's
`qtractorVst3Plugin.cpp`, `Handler::restartComponent` acts only on
`kReloadComponent` from 1.6.5 onwards. In 1.7.1 (released 19 December
2026), `Impl::initialize()` no longer calls `setActive(true)`; activation
waits until processing has been set up. So neither the early restart nor
the null `impl()` can happen there.

**Headless check.** Qtractor 1.5.11 and 1.7.1 were built from their tags
on Ubuntu 24.04 (x86-64, Clang, VST3 only). A one-line test-only change
let each run without an ALSA sequencer, which the machine lacked. Each
opened a session with Convolver's VST3 plug-in on the Master bus, holding
the stereo first-use filter, under Xvfb on a JACK dummy server at
48000 Hz. A run passed if Qtractor was still running 15 seconds later and
the Convolver log showed `Started at` and the loaded filter.

| Convolver VST3 | Qtractor 1.5.11 | Qtractor 1.7.1 |
| --- | --- | --- |
| 1.4.14 (`d4ea55e`) | Segmentation fault, as jrp saw | Ran, filter loaded |
| `main` with HOST-24 (`ed86b83`) | Ran, filter loaded | Ran, filter loaded |
| VST3-42 (`f1cfa89`) | Ran, filter loaded | Ran, filter loaded |

No audio was measured and the mixer's Add Plugin was not used, so this
adds to jrp's retry rather than replacing it. The bug is Qtractor's and is
fixed upstream. Convolver keeps HOST-24's guard for 1.5.11, which Ubuntu
26.04 still packages.

