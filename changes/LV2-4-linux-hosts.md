<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# LV2-4

## Changed

- Plug-ins (LV2-4): the LV2 guide says how to play a filter in Jalv
  without a plug-in host, through JACK or PipeWire's JACK layer, and to
  keep Latency at 0 there, because Jalv 1.6 tells JACK the latency on the
  wrong ports. See [the LV2 plug-in](../docs/use/plugin-lv2.md#lv2-filter-files).

## For contributors

- Host testing (LV2-4): Jalv 1.6.8, 1.8.2 and 1.10.0, Carla 2.5.8 without
  its window, PipeWire 1.6.11's `filter-chain` and Jalv through `pw-jack`
  were tried on JACK's dummy driver on 12 December 2026; the results are in
  the [host matrix](../docs/develop/host-testing.md#jalv-and-carla). HOST-20
  to HOST-22 file a JACK client, a PipeWire device and ALSA, for users
  whom Jalv and `filter-chain` do not serve.
