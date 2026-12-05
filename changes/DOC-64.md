<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-64

## Added

- Documentation (DOC-64): the user guides as a website, at
  <https://jrp2014.github.io/convolver/>, with a sidebar, search and tabs
  for macOS, Windows and Linux, built from the same pages in `docs/use/`.
  The README and the release notes link it.

## For contributors

- Documentation (DOC-64): `scripts/build_user_site.py` stages `docs/use/`
  and builds it with the latest stable MkDocs NG; lint's pre-commit builds
  it strictly when the guides change, and the `User-guide website` workflow
  publishes it from `main`. See
  [the user-guide website](../docs/develop/documentation.md#the-user-guide-website).

## Decisions: Documentation

- **5 December 2026.** The user-guide website is built with MkDocs NG, the
  maintained continuation of MkDocs 1.x, rather than the unmaintained
  MkDocs 1.6.1 or Zensical, which is not yet at 1.0. jrp: "Build the
  user-guide site with MkDocs NG from the existing docs/use pages, with
  search, a sidebar and per-system tabs that still read properly on
  GitHub", with `install.md`'s macOS, Windows and Linux sections as the
  first check. See
  [the user-guide website](../docs/develop/documentation.md#the-user-guide-website).
