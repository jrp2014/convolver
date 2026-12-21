#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# The validator 0.4.1 Linux x86-64 asset contains an older tarball name.
set -euo pipefail
destination=${1:?supply the destination directory}
work=$(mktemp -d)
trap 'rm -f "$work/validator.zip" "$work/validator.tar.gz"; rmdir "$work"' EXIT
url=https://github.com/free-audio/clap-validator/releases/download/0.4.1
curl -fsSL --retry 2 "$url/clap-validator-0.4.1-127-g152b982-ubuntu-22.04.zip" -o "$work/validator.zip"
echo "49edadcfb407ea0dd946ce418300e853fbd2660fa4b0d00e4f19ff8eef24ad90  $work/validator.zip" | sha256sum -c -
unzip -p "$work/validator.zip" '*.tar.gz' > "$work/validator.tar.gz"
mkdir -p "$destination"
tar xzf "$work/validator.tar.gz" -C "$destination" clap-validator
"$destination/clap-validator" --version
