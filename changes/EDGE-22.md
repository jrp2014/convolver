<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-22

## Added

- Command line (EDGE-22): `convolver --combine FIRST SECOND --output NEW.cfg`
  takes filters in series, such as a room correction and then a crossover, and
  writes one equivalent filter, a new `.cfg` with one WAV beside it.
