<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# What the released 1.4.99 does with a version 7 state

[Archived test results](../README.md) · [Version 7](../../../develop/plugin-state-format.md#version-7)

27 December 2026, on a cloud machine (Linux x86-64). The VST3 and LV2
plug-ins came from the published `Convolver-1.4.99-linux-x86_64.zip`. A small
program linked with EDGE-20's branch wrote each state, loaded the released
plug-in as a host does, gave it the state, played 1 on both inputs for 40
blocks of 512 frames at 48 kHz, and read back what the plug-in saved. The
Audio Unit was not tried: it needs a Mac.

The version 7 state held a stereo filter at half level, output 1 trimmed by
20 dB and inverted, output 2 muted, and **Never play unfiltered sound**
ticked. A second state held only the tick, with no filter.

| Case | VST3 plays | LV2 plays | Both then save |
| --- | --- | --- | --- |
| A project or session opened with it | Silence from the first frame | The same | A failed load and no filter: **the filter and the settings are lost** |
| Given while another filter plays | That filter, unchanged | The same | The filter that plays |
| The tick alone, no filter | Silence from the first frame, not the input | The same | A failed load |
| LV2 only: a file's path saved beside the state, as versions before 7 save it | Not tried | **The file, at full level on both outputs, its mute and trim gone** | The file's filter and its path |

VST3's `setState` returned an error each time, and so did LV2's `restore`,
except in the last case, where it reported success. The Convolver log said
that the state "was saved by a newer version of Convolver (state version 7;
this version reads versions 1 to 6)" and to update Convolver.

The last case is why the LV2 plug-in saves no path beside a version 7 state.

## A pair of filters

The same day, with the published plug-ins from the same ZIP and a preset made
by EDGE-4's branch: `convolver-preset --bank --slot A=half.wav --slot
B=quarter.wav pair.vstpreset`, two stereo filters at 0.5 and −0.25. A small
program played 1 on both inputs for 40 blocks of 512 frames at 48 kHz, in
real-time mode, and gave the LV2 plug-in the state from the same preset.

| Case | 1.4.99, VST3 and LV2 | The branch, VST3 and LV2 |
| --- | --- | --- |
| The pair first | Refused; silence from the first frame; both save a failed load and no filter: **both filters are lost** | 0.25 from the first block: A, turned down to B; both filters saved |
| The pair while a filter at 0.4 plays | Refused; that filter plays on unchanged and is what they save | 0.4, then 0.25, never more than 0.4; both filters saved |

The log of 1.4.99 gave the same reason as above. LV2 saved no path in any case.
