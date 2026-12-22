<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# VST3-33

## Fixed

- Plug-ins (VST3-33): on Windows, Narrator reads the VST3 window's Gain
  and Mix sliders as their settings, such as "−12 dB" and "100% wet",
  instead of a percentage of the slider's travel. Each slider gives UI
  Automation its own element with that value, so the Windows plug-in now
  also loads Windows' own `UIAutomationCore.dll`, which the release
  policy allows. See
  [the plug-in window](../docs/use/plugin-window.md#on-windows).
