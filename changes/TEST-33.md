<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-33

## For contributors

- Tests (TEST-33): `tests/au/remote_view.swift` prints each stage as it starts
  (making the unit, its view, the window, the controls, the picture, the
  resizes) with the time, names the stage it waits in when it ends without a
  result, and says when its own main thread is what stopped. The 90-second
  limit is unchanged
  ([the Audio Unit's window](../docs/develop/plugin-testing.md#plug-in-format-tests)).
