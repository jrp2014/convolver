<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# COMPAT-1

## For contributors

- Tests (COMPAT-1): the upgrade tests keep the files of the published
  0.23.2: its examples, the audio its own command-line tool and VST3
  plug-in rendered, its LV2 state and its macOS arm64 Audio Unit state.
  Every render and state matches 0.22.87's byte for byte; only the
  examples' folder (`examples/`, not `presets/`) and a paragraph added to
  their README differ.
  See [upgrade tests](../tests/upgrade/README.md).
