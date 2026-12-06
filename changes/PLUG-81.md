<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-81

## For contributors

- The VST3 window reads an ordinary report in one processor control-lock
  acquisition. Both windows use the published latency choices. The Mac
  window takes typed parameter metadata and edit callbacks from each
  adapter. The Windows window reuses its accessibility service and the
  system brush, and positions its controls in one batch (PLUG-81).

## Done

- [x] **PLUG-81 — Code the adapters and windows repeat.** The three
  adapters share the estimate result and error wording. VST3 and the
  Audio Unit report the libsndfile version when using that reader.
  VST3 uses the SDK for ID-only messages and owns its Bypass text
  conversion on the parameter. The windows share latency lookup and
  retain their native controls and accessibility.
