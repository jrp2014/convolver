<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# GAIN-6

## For contributors

- Tests (GAIN-6): `native.engine` checks one tap's saddle-point exponent
  for Auto (Estimated) gain against high-precision references where every
  term of the closed form matters (t = 0.1 to 30), and checks the series
  used below t = 0.01 directly, so a wrong or missing series term now
  fails. The earlier check used only values where the changed terms
  vanish. The gain calculation is unchanged.
