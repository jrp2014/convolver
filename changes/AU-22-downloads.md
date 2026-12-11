<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# AU-22

## Changed

- Plug-ins on macOS (AU-22): GarageBand runs plug-ins in Apple's Audio Unit
  hosting process, whose sandbox never lets them read the Downloads or
  Desktop folder, even a file chosen in the window. A filter, sound file or
  preset refused there now says so and asks for a copy of the filter's
  folder in your Music folder, for example `Music/Convolver`. See
  [GarageBand](../docs/use/plugin-hosts.md#garageband).
- Diagnostics (AU-22): a file the system would not let Convolver read now
  gives the system's own reason, such as "Operation not permitted" or
  "Permission denied", at the end of its cause.
