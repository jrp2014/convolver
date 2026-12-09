<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-81

## For contributors

- Agent setup (DOC-81): the rules jrp had given agents only in conversation
  now live in the repository: fewer, larger pull requests; listing a pull
  request's jobs by name before calling it green; reporting each CI failure
  when first seen; naming the surviving test before retiring one; commands
  for jrp written for an interactive zsh; user pages that let a capable
  reader skip the basics. The full CI rules in the
  [workflow guide](../docs/develop/workflow.md#full-ci-runs) are shorter, a
  `release` skill links Claude Code sessions to the
  [releasing guide](../docs/develop/releasing.md), and `AGENTS.md` asks agents
  to search the decisions log rather than read it whole.

## Done

- [x] **DOC-81 — Streamline the agent setup around how jrp works.**
  9 December 2026 ([workflow](../docs/develop/workflow.md#full-ci-runs)).

## Decisions: Direction

- **4 December 2026.** Group work into fewer, larger pull requests, since
  each full CI run takes long, weighing the risk of what is grouped. See
  [full CI runs](../docs/develop/workflow.md#full-ci-runs).
