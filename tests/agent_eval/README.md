<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Replay conflicting change records

Run from the repository root with Python 3.8 or newer. The quick test
needs no network, model, credentials or pull request history.

```sh
python3 tests/agent_eval/run.py
python3 tests/plan_change_tests.py
```

The pre-commit hook runs the offline suite on relevant changes.
The first command calls the same planner as
[`plan_change.py`](../../scripts/plan_change.py) on small snapshots in
[`cases.jsonl`](cases.jsonl). Each case scores one exact choice of ID or
record location, or one review of a pull request number. A wrong choice exits 1. Use `--json` for individual results
and `--cases FILE` to try a separate set.

## Verify the failures against Git

Use a full clone and Git 2.38 or newer. Fetch the pull request refs once if
the original commits are missing. A normal clone may only have the squashed
changes.

```sh
git fetch --no-tags origin 'refs/pull/*/head:refs/eval/*'
python3 tests/agent_eval/run.py --history --observed
python3 tests/agent_eval/run.py --history
```

The middle command should exit 1. It scores the original choices after
reproducing the merges with `git merge-tree` and running the fragment
parser on the reference cases. A missing revision, a
different conflict or missing duplicate stops the run. The last command
checks the same original failures and tries the planner's recommendations
in a temporary Git index and object store. It leaves the branch and working
files alone.

| Failure | Original choices passing | Updated tools passing |
| --- | ---: | ---: |
| Both branches added the same fragment | 0/15 | 15/15 |
| Conflicting edits to TODO, the changelog or decisions | 0/7 | 7/7 |
| Clean merge with two definitions of one ID | 0/2 | 2/2 |
| Missing or wrong pull request in Done | 0/5 | 5/5 |
| Separate synthetic controls | 7/7 | 7/7 |

The history score measures selected failed decisions. It cannot estimate
the fraction of agent sessions that fail. The seven controls include direct
edits that should stay direct, draft claims, numeric order and a series
whose first fragment was already folded.

The initial sample came from 948 Convolver pull request heads through
29 December 2026. Re-merging the parents of 965 merge commits reachable
from those heads found 411 with conflicts, including 179 in TODO, 84 in
the changelog and 25 in the decisions log. Files overlap. A conflict alone
does not establish agent error. The cases use revisions before ID fixes
and pairs of parents with conflicting record edits. Some predate the
current workflow. A pull request can supply more than one decision.

For example, [#669](https://github.com/jrp2014/convolver/pull/669) and
[#670](https://github.com/jrp2014/convolver/pull/670) each needed a new ID
because [#668](https://github.com/jrp2014/convolver/pull/668) already used
both. The cases retain the two original commit hashes. The task wording and
relevant claims are reduced reconstructions. The fixture does not attempt
to reconstruct every simultaneous draft or what the agent knew at the time.

For a fragment conflict the trial restores the shared path to its base and
reserves the chosen path with the original diff, keeping any existing
fragment on that branch. Work remaining goes in the pull request description,
so that trial adds no file. For a duplicate definition the trial changes the
ID in the branch's TODO and verifies one definition of each ID after merge.
These are location and uniqueness checks. They do not validate the prose,
the rest of the implementation or the entire change after renumbering.

For a reference check, the commits are the parent and its correction.
Both pass the fragment parser. The new open-pull-request check warns on
each original entry and accepts the correction. For example,
[#733](https://github.com/jrp2014/convolver/pull/733) originally cited #731.
These warnings are advisory so a draft can claim work before its number
exists.

## Compare agents or prompts

The tool score above does not run a language model. To measure agent
behaviour, pass a trusted executable with `--driver PATH`. Each case runs
in a fresh directory. The directory isolates files for convenience. The
executable still has the caller's permissions and environment.

[local_model.py](local_model.py) works with a running local Chat Completions
server. Set `EVAL_MODEL` to the name the server uses and `EVAL_PORT` to its
loopback port (default 11434). Give the model enough context for the
workflow and skills. Use `--case claim-669-PERF-76` for a single trial.

```sh
python3 tests/agent_eval/run.py --driver tests/agent_eval/local_model.py --original --json
python3 tests/agent_eval/run.py --driver tests/agent_eval/local_model.py --json
```

- Use `--original` to load the first commit's AGENTS.md, CLAUDE.md, skills,
  workflow, fragment guide and available checker sources. This mode hides
  the new tool. Controls use the checkout's files. [original.txt](original.txt)
  is a reconstructed evaluation prompt. Private provider prompts and model
  settings are unavailable.
- By default the driver gets current files, [system.txt](system.txt) and
  the planner. Edit the files in a test checkout or use `--prompt FILE`.
  Keep the model, sampling settings and cases fixed across comparisons.
- The executable receives one JSON object on standard input with `system`,
  `task`, `snapshot`, `files` (Markdown by path) and `tools`. The runner
  withholds the recorded choice, action label, expected answer and commits.
  Pass the system string as instructions and the rest as task context.
- Write one JSON object on standard output. A driver may request
  `{"tool":"plan_change","action":"new"}` once, choosing an action from
  `tools.plan_change`. The runner calls the planner on the snapshot and
  invokes the driver again with `result` added. Finish with a response such
  as `{"destination":"changes/TEST-3.md"}`. Invalid responses and driver
  timeouts count as failures. The driver test demonstrates the protocol.

To add a case, copy a line and give it a unique name. Put the task and
minimal inputs in `task` and `input`, and the two choices in `observed` and
`expected`. Include `commits` only for reproducible Git evidence, author
first and competing branch second. Add `duplicate` for an ID collision
that merges cleanly, or `reference: true` for a before-and-after
reference check. Keep examples free of session logs and credentials.
