<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Qtractor 1.5.11 crash on inserting the VST3 plug-in, 19 December 2026

> **Dated record.** jrp's host test of a source build of 1.4.14
> (`d4ea55e`) in Qtractor 1.5.11 on Ubuntu 26.04.1 (ARM64), and how its
> crash traces were read. jrp's retry with the HOST-24 branch is under
> [Outcome](#outcome).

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
settings, buses), and tells it at its next call instead, so a host like
Qtractor 1.5.11 is not re-entered half-built. jrp's retry of that branch in
Qtractor 1.5.11 on the same machine, the same day, inserted the VST3
plug-in, restored both sessions and played the filter as expected. The
[host notes](../../use/plugin-hosts.md#qtractor) record it.
