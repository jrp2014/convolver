<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REAPER's small windows, and Narrator after a menu, 28 December 2026

jrp's Windows check of 1.5.0 left two things unexplained
([record](2026-12-27-release-evidence-1.5.0.md#windows-by-hand)): scroll bars
around a small window in REAPER (PLUG-133), and Narrator silent after **Copy
Data** (VST3-53). Both were looked into on
other machines, and jrp then tested Narrator separately.

## REAPER gives the least size and scrolls it

REAPER 7.86 x64 ran under Wine 9.0 at 200% scaling with a MinGW build of the
plug-in, at the source of #918 (`535d8252`). A small program read every
window's size; the FX window was sized by a program and by dragging its
corner. Sizes are pixels, two to a point.

| FX window, inside its frame | Convolver's window | REAPER's scroll bars |
| --- | --- | --- |
| 1120 × 1327 (as opened) | 1120 × 1280 | None |
| 1120 × 1105 | 1120 × 1058 | None |
| 1090 × 1327 | 1120 × 1246 | Sideways |
| 990 × 1055 | 1120 × 1032 | Both |
| 890 × 1055, dragged | 1120 × 1032 | Both |

REAPER asks for the least size (560 points wide; 516 tall here, which depends
on the system's font) and gives the view that, but does not stop its own
window at it. What does not fit, Bypass and the number boxes at the right and
Latency at the bottom, is behind REAPER's scroll bars. Closed and opened
again, the FX window fitted the least size and had none. Convolver keeps its
least size, and the [guide](../../use/plugin-hosts.md#reaper) says what
happens.

## What Narrator says after a menu

A small window with the plug-in's own `ScreenReaders` announced words to
Narrator on GitHub's Windows machines, and read back what Narrator had said
from its Speech Recap and its "copy last phrase" key. No plug-in host was
involved. The first tries ran on Windows 11 on Arm (build 26200), each in a
button with the plug-in's own element, as **Plot options** is
(runs of [`9908ccae`](https://github.com/jrp2014/convolver/actions/runs/52280436655),
[`3b290209`](https://github.com/jrp2014/convolver/actions/runs/52281154471),
[`c6200c3f`](https://github.com/jrp2014/convolver/actions/runs/52281984169) and
[`a214f746`](https://github.com/jrp2014/convolver/actions/runs/52283046755)):

| After the menu closes | Narrator says |
| --- | --- |
| Words at once, or up to 1 s later (as in 1.5.0) | Nothing: it stays at "Copy Data, menu item" |
| Escape, no words (as in 1.5.0) | Nothing |
| The focus event, words up to 1 s later | "Plot options, menu button, collapsed", not the words |
| The focus event, words 1.5 s later | The button, then the words in one try of two |
| The focus event, words 2 s or 2.5 s later | The button, then the words, in all four tries |

A plain button, whose focus Windows tells by itself, was read again, but words
said within 0.5 s of its menu closing were lost there too. That is where a
file chosen from Choose Filter's menu and refused at once is announced. The
importance given to the words made no difference within 1 s, nor did raising
them from the button instead. Without a menu words were said, but for one try 0.3 s
after the focus moved.

So two things kept Narrator silent: the focus event was missing, and it drops
words while it reads the window and control after a menu.

A version that raised the event and held words for 2.5 s was tried at commits
`8f21a21c` ([run](https://github.com/jrp2014/convolver/actions/runs/52284478730)) and `973aa92c`
([run](https://github.com/jrp2014/convolver/actions/runs/52285145455), Windows 11 only):

| Machine | A choice by keys | A choice by the mouse | Escape | A refusal |
| --- | --- | --- | --- | --- |
| Windows Server 2025, x64, two jobs | Said, 6 of 6 | Said, 4 of 4 | The button is read, both times | Said, 4 of 4 |
| Windows 11 on Arm, four jobs | Said, 4 of 4 | Not heard: another window took the focus | No result: that window was in the way | No result, for the same reason |

On Windows 11 only each job's first try counts. The mouse click then brought
Windows' own first-run window ("Choose privacy settings for your device") to
the front, and Narrator read that; keeping the test's window on top did not
stop it, and it was in the way of the tries after.

## jrp's own tests of 1.5.0

The same day jrp ran a separate UI Automation listener beside Narrator
(10.0.26100.10075, Windows 11 on Arm build 26300, 200% scaling), with the
installed 1.5.0 in REAPER 7.86 and with small programs outside it:

| Test | The listener received it | Narrator said it |
| --- | --- | --- |
| Copy Data in REAPER, once by a click and once by Space | 2 of 2 | 0 of 2 |
| Copy Diagnostics in REAPER, the same way | 2 of 2 | 2 of 2 |
| "Data copied" from a focused button | Yes | Yes |
| "Data copied" after a plain Windows menu, without Convolver's code | 2 of 2 | 0 of 2 |

Another priority, other words, a focus event, and delays of 0.1, 0.4 and 1 s
did not make Narrator say it; a focus event could make it read the window's
and the button's names. A delay of 3 s worked once in the program without
Convolver's code, too few tries to call any delay safe. With Convolver's
element the 3 s trial was inconclusive, as input to the virtual machine became
unreliable. What Narrator does inside was not traced, so the precise cause is
unknown; NVDA and other Windows builds were not tried. For someone who relies
on Narrator it remains a real gap in the window.

Both sets agree: Convolver sends the notification, and Narrator drops it after
a menu. jrp chose to record that as Narrator's limitation (PLUG-111) and not
to add an arbitrary delay, so the hold was taken out before it was merged. The
focus event stays: in the test window Narrator then read the button again
after a menu, where it said nothing before. That was not tried in a host.
