<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# CI-123

## For contributors

- CI (CI-123): the workflows' package installs now find a failing source
  outside Ubuntu also where its file names the repository without a
  trailing slash (`deb https://packages.microsoft.com resolute main`), or
  in another case or with a port, instead of dropping good Ubuntu mirrors.
  See [CI](../docs/develop/ci.md#action-versions-and-dependency-caches).
