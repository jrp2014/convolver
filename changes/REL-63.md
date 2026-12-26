<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-63

## For contributors

- Release downloads (REL-63): an archive whose download stops early is now
  downloaded again, and refused if it stays short. It was accepted, and
  recorded under the short file's checksum, for every dependency that
  publishes no checksum of its own.
- When GitHub does not say whether it publishes a digest for an archive
  (REL-63), the record and a warning now say that the archive went
  unchecked, instead of recording that no digest exists. The release
  workflow signs in for that question, which GitHub answers only so many
  times an hour otherwise.
- `resolve.py` (REL-63) explains a `--version` without a name, and a Git
  host that does not answer in time, in one line instead of a traceback.

## Done

- [x] **REL-63 — Refuse a release download that was cut short.** 26 December
  2026, from the codebase audit of v1.4.82
  ([supporting libraries](../docs/develop/build.md#supporting-libraries)).
