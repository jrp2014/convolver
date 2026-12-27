<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-119 (follow-up)

## Changed

- Plug-in windows (PLUG-119): the notice that Convolver has run late shows
  when three blocks run late within ten seconds, and goes after ten seconds
  without one, so a stray late block brings no lasting warning. **Processing
  time** in Details still counts them all. See
  [when Convolver runs late](../docs/use/plugin-window.md#when-convolver-runs-late).
- Plug-in windows (PLUG-119): a reverb whose fade is cut short now says only
  "Estimated decay time 1.9 s." **More about this filter** says which part of
  the fade the estimate comes from.

## Decisions: Plug-in behaviour

- **27 December 2026.** The simpler window's notice of late blocks is for
  trouble that needs action now: "Three isolated late blocks over an
  afternoon shouldn't leave a permanent warning." It takes three within ten
  seconds and clears after ten trouble-free seconds; cumulative figures stay
  in Details. An estimated decay time is given without the range it was
  fitted to, which is in More. jrp agreed with the window's other choices as
  merged in #903: how a fade is measured, naming the speaker only when there
  is more than one, naming the folder where the Windows examples are missing,
  the small Latency menu with its full click target, and leaving a pending
  gain to the Gain row. See
  [when Convolver runs late](../docs/use/plugin-window.md#when-convolver-runs-late).
