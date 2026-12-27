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
