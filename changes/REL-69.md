<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-69

## Fixed

- The Mac installer (REL-69): its report on older copies in your own
  Library no longer loses its last line in the installation log. Now and
  then macOS drops the line that an installer's script writes just before
  it ends, such as the one that says your older tools were removed. The
  removal itself was not affected. The installer's scripts now stay for a
  second after their last line.

## For contributors

- The Mac installer check (REL-69): when it fails on what the tidy script
  did, it also prints the end of the installation log. It failed overnight
  on 31 December 2026 because that script's last line was missing. The
  failure of 15 December that TEST-12 put down to a late line may have been
  the same: that check did not wait, so it cannot tell.

## Done

- [x] **REL-69 — Keep the last line of the Mac installer's scripts in the
  installation log.** 31 December 2026
  ([intermittent failures](../docs/develop/ci.md#intermittent-failures)).
