---
name: release
description: Prepare or follow up a Convolver release or preview (notes pull request, tag runs, candidates, Mac smoke, evidence, the draft jrp publishes, records afterwards). Use when asked to cut, prepare, re-cut or finish a release here.
---
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Prepare a release

The procedure lives in the [releasing guide](../../../docs/develop/releasing.md);
this skill only says which section to follow. If a step seems missing, add it
to that page, not here. The link checker checks these links.

- **Notes and tag:** the release-notes pull request and the tag its merge
  makes, as the start of
  [publishing a preview](../../../docs/develop/releasing.md#publishing-a-preview)
  describes; it folds the [change fragments](../../../docs/develop/workflow.md#change-fragments).
- **Tag runs and candidates:** steps 1 and 2 of
  [publishing a preview](../../../docs/develop/releasing.md#publishing-a-preview)
  (every workflow by hand on the tag, signing on macOS as
  [sign a macOS candidate](../../../docs/develop/releasing.md#sign-a-macos-candidate)
  says), then wait for all of them to pass.
- **Smoke test:** jrp runs the
  [smoke test for a release](../../../docs/develop/host-testing.md#smoke-test-for-a-release)
  on his Mac, guided by `scripts/mac_smoke.sh`; give him the command and ask
  for its log.
- **A full release:** the evidence and checks in
  [production gates](../../../docs/develop/releasing.md#production-gates).
- **Draft and afterwards:** steps 4 to 7 of
  [publishing a preview](../../../docs/develop/releasing.md#publishing-a-preview),
  then [after publishing](../../../docs/develop/releasing.md#after-publishing-make-it-findable).

The rules that apply everywhere are in [AGENTS.md](../../../AGENTS.md). jrp
merges, approves the signing environment and presses **Publish**; never tag
by hand, move a tag or publish.
