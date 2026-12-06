<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-71

## For contributors

- Plug-ins (PLUG-71): a new Latency while a processor plays goes through
  one helper in every format, `change_latency()`: it builds the processor
  as an activation does, hands it to the audio side and gives the log line,
  which VST3, the Audio Unit and LV2 each built for themselves. VST3 and
  the Audio Unit also share the tail they publish for the host
  (`published_tail()`) and the steps their windows read a chosen file with
  (`chosen_file_check()`, `read_chosen_request()`) and read a waiting list
  again (`retaken_list()`). VST3 keeps its control lock across the file
  read, where the Audio Unit releases it: unchanged, so a chosen file is
  still checked against the state it is installed into. VST3 now clamps
  the published tail to its 32-bit field as the Audio Unit did; no filter
  the plug-ins accept comes near it. No change in behaviour: the adapter
  tests pass unchanged.

## Done

- [x] **PLUG-71 — One live Latency change for every format.**
  6 December 2026.
