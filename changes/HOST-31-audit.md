<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-31

## For contributors

- Releasing (HOST-31): four faults that jrp's audit of 1.6.15 found in the
  Mac release smoke test and its scripts are fixed.
  - `scripts/mac_smoke.sh` run again in the same folder emptied the
    earlier run's results and log and removed its `work` folder, which
    holds the project saved with the previous release. It now moves
    whatever an earlier run left into a folder named `earlier-` and the
    date and time before it writes anything, and stops untouched when it
    cannot. See
    [smoke test for a release](../docs/develop/host-testing.md#smoke-test-for-a-release).
  - The window by script counted a refused filter as said whenever a new
    line of the window held the word "playing", "not playing" too. It now
    needs a line that names the file as not loaded and a line that says
    "Still playing" with the name of the filter before it. The render
    that shows the echo playing on is as it was.
  - The trial's check of a filter in a host at another sample rate
    passed on any Status that did not begin "Loaded", so on one that
    could not be read as well; on jrp's Mac it had passed on "Waiting
    for host". It now passes only on "Mismatch", is skipped with its
    reason when the host plays nothing, and fails otherwise.
  - The trial's warning about a sound output that does not offer 48 kHz
    read a range of rates, such as 44100-96000, as one name, and lost
    the output's row when the same device was also the default input.
    It now reads ranges and keeps both rows; the rate is still put back
    once for a device.
