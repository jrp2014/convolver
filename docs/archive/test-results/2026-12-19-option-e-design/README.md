<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Option E window design, as agreed on 19 December 2026

19 December 2026. jrp agreed Option E as the design of Convolver's window
([decision 23](../../../project/plans/2026-12-12-filter-banks-outputs-and-display.md#jrps-decisions)),
after two walkthroughs of an interactive mock-up and its native
measurements. This record holds the final measurements, pictures and
checks, so that the production window (PLUG-102 and the steps after it)
can be checked against what was agreed.

**In short:** the everyday window fits its three sizes on macOS and on
Windows at every display scale, except Speakers at 560 × 640 on Windows
at 125% to 200%, which scrolls (decision 23). The comparison needs 640 points of 640 at
560 wide on the Mac and 659 of 680 at 760 and 960. A single reverb needs
468. States designed as exceptions scroll their workspace, with the top
and playback in view and a fade cue at the workspace's bottom edge. The
interactive mock-up passed all 63 scripted checks of the walkthrough's
journeys.

## Where the measurements come from

Pull request #663 (PLUG-101, step 0 of the
[filter banks plan](../../../project/plans/2026-12-12-filter-banks-outputs-and-display.md#phased-delivery))
laid the window out with each system's own controls, with no plug-in code:
an AppKit probe and a Win32 probe sharing one description of the
content. Both ran on the regression workflow's macOS and Windows jobs
(run 50528275680, commit `700bd17` on the pull request's branch; GitHub
keeps the branch's commits under `refs/pull/663/head`). The probes were
removed when the design was agreed, so these files are the record.

- macOS 26.7.3, system font 13 pt, in Light and Dark.
- Windows on GitHub's `windows-latest` runner, Segoe UI, at 100%, 125%,
  150% and 200% display scaling, simulated on a 96 DPI screen.
- Margins 20 points at the sides and 12 above and below, gaps 8, the
  plot's curves at least 110 points.

"Needs" is the height with the workspace's flexible part at its least
(the plot's curves, three table rows or three lines of technical
details).

## The agreed sizes

| State | Size | macOS needs | Windows needs, 100% to 200% |
| --- | --- | --- | --- |
| One reverb | 560 × 640 | 468 | 468 to 480 |
| Comparing B and D, Left treble adjusted | 560 × 640 | 640 | 621 to 634 |
| The same, more precision | 760 × 680 | 659 | 642 to 656 |
| The same | 960 × 680 | 659 | 642 to 656 |
| Speakers | 560 × 640 | 626 | 632 to 662 (scrolls at 125% to 200%, decision 23) |
| Speakers beside Response | 960 × 680 | 603 | 590 to 602 |
| Speakers beside Response | 1,152 × 680 | 627 | 611 to 625 |

The exceptions at 560 × 640 scroll their workspace by design: several
problems at once, Before and Now with a newer version on disk, a sample
rate that does not suit the filter (651 on macOS, and on Windows at
150%), long names, a problem too long for its area, Details, and every
disclosure open. Each mock-up's full row is in the size tables.

## Files

| File | What it holds |
| --- | --- |
| [`sizes-macos.md`](sizes-macos.md), [`sizes-windows.md`](sizes-windows.md) | Every mock-up's height by region, the flexible part at the size, rows cut short, and the contrast of each colour |
| [`accessibility-macos.md`](accessibility-macos.md), [`accessibility-windows.md`](accessibility-windows.md) | Every control's role and accessible name as VoiceOver and Microsoft Active Accessibility read it |
| [`walkthrough-checks.txt`](walkthrough-checks.txt) | The 63 scripted checks of the interactive mock-up, all passing |
| [`macos/`](https://github.com/jrp2014/convolver/tree/v1.4.99/docs/archive/test-results/2026-12-19-option-e-design/macos) at v1.4.99 | Each mock-up in Light, and four in Dark |
| [`windows/`](https://github.com/jrp2014/convolver/tree/v1.4.99/docs/archive/test-results/2026-12-19-option-e-design/windows) at v1.4.99 | Each mock-up at 100%, and six at 150% |
| [`walkthrough/`](https://github.com/jrp2014/convolver/tree/v1.4.99/docs/archive/test-results/2026-12-19-option-e-design/walkthrough) at v1.4.99 | Each step of the scripted walkthrough, the bottom edge at 560 and the Speakers view 22 points short |

The pictures were removed from `main` on 26 December 2026 to keep the
number of files down (DOC-108); the links open them at the v1.4.99 tag.
They are reduced to 256 colours; the contrast figures were measured on the
originals.

Two things the record does not settle, which PLUG-102 checks on the real
window. The macOS size tables give only how many controls Tab reaches
with Full Keyboard Access off ("Tab reaches 2"); no keyboard order was
recorded. Most macOS mock-ups list one text area without a name of its
own (`AXTextArea`, marked `!`); it was not traced before the probes were
removed, so the real window's tests either name it or show it is the
system's field editor rather than a control of the window.

## The walkthroughs

Both of jrp's walkthroughs on 19 December 2026 were run for him by an
agent operating the Mac mock-up, not by a person new to Convolver, so a
walkthrough with a new listener moves to PLUG-102, on the real window.
What they found, and what changed:

| Found | Changed |
| --- | --- |
| Reload did nothing until a version was kept | Reload replaces Now and keeps Before, as its note says |
| Keeping Before changed its drawn response | Each filter keeps its own response in every role |
| Clip-safe left stale matching figures | Matching is worked out again after Clip-safe |
| The scope of speaker settings was buried | "These settings apply to every filter in the bank." sits right under the Adjusting heading |
| A reverb user could not tell which workspace to pick | "Show: Response · Speakers · Details" (decision 22) |
| "B plays 0.3 dB lower, C plays 2.5 dB lower" read as two extra cuts | "B keeps playing. Use Clip-safe protects both filters from clipping and keeps their levels matched."; the cards keep their totals and Details breaks them down |
| Text was cut at the bottom edge with no cue, and the window grew past 680 with Speakers beside | With Speakers beside, as without, the workspace scrolls within the height the host gave, and fades at its edge while more lies below |
| Command-A then typing gave −20.0 for −2 | A standard Edit menu; the plan has the editors handle these keys in the field |
| Reload after Keep Before lost the version on disk | The version on disk is tracked apart from the versions loaded |
| A walkthrough start could not be repeated | The start resets the example's settings |

## Decisions

The window's decisions are recorded in the plan as decisions 17 to 23,
and in the pull request's change fragment until it is folded into the
[decisions log](../../../project/decisions.md).
