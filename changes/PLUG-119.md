<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-119 (layout)

## Added

- Plug-in windows (PLUG-119): with no filter loaded, the window says "Choose
  a filter to start." and has **Choose File…** and **Try an Example** side by
  side. Before, the examples were reached only through the Choose Filter
  menu. See [with no filter loaded](../docs/use/plugin-window.md#with-no-filter-loaded).
- Plug-in windows (PLUG-119): when Convolver has run late several times, so
  that the sound may have clicked, a notice says so and suggests a larger
  Latency. See
  [when Convolver runs late](../docs/use/plugin-window.md#when-convolver-runs-late).
- Plug-in windows (PLUG-119): Response, Speakers and Details fade out at the
  edge that has more beyond it, so it is plain that they scroll.

## Changed

- Plug-in windows (PLUG-119): Response gives the plot much more room.
  **Plot shows** is now in **Plot options**; the words under the plot appear
  only while what you hear differs from it; and the selected speaker's level
  is in Speakers only. See
  [the window](../docs/use/plugin-window.md#what-the-window-shows).
- Plug-in windows (PLUG-119): for a reverb, Response now says in one sentence
  how long it takes to fade, such as "Fades by 60 dB in 1.9 s." It gives an
  estimate where the fade is cut short, and the reason where there is no
  reliable one. The figures are in More about this filter.
- Plug-in windows (PLUG-119): Latency is one small grey line at the foot of
  the window.
- Windows (PLUG-119): where the examples are missing, **Try an Example** is
  dimmed and names the folder that was checked. Before, it was left out.

## For contributors

- Tests (PLUG-119): `first_view()` in both windows' tests. See
  [plug-in format tests](../docs/develop/plugin-testing.md#plug-in-format-tests).
