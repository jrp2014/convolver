<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-1-wording

## Changed

- Documentation (REL-1): the README and the user guides no longer call
  Convolver a developer preview. Their preview notices are gone, "preview
  package" is now "package", and three headings are renamed, keeping their
  old anchors: [what a package contains](../docs/use/install.md#what-a-package-contains),
  [unsigned downloads](../docs/use/install.md#unsigned-downloads) and
  [projects from earlier versions](../docs/use/plugins.md#projects-from-earlier-versions).
  The issue form for what worked and what did not is now **Feedback**.

## Decisions: Releases

- **5 December 2026.** For 1.0, jrp: "I would not prioritise
  backward compatibility at this stage, which is really just a beta, until
  we have had many more external users." 1.0 makes no promise that
  projects, presets or diagnostic codes keep working in later versions; a
  version that changes one says so in its release notes. The issue form is
  called Feedback ("no need for Preview"). The release notes do not repeat
  the C++ interfaces the previews' library users lose (REL-19's changelog
  entry lists them): "there are not enough users out there for it to
  matter. It will matter later." See
  [old and new versions](../docs/use/presets.md#old-and-new-versions).
