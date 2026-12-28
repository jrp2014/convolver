#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Installs Ubuntu packages on a CI runner as `sudo apt-get update` and
# `sudo apt-get install -y OPTIONS PACKAGES` would, but does not wait on a
# slow mirror (CI-99). On 8 December 2026 the Ardour job spent 27 min 53 s
# fetching 80.9 MB from the runner's first mirror, which usually takes
# seconds. Here the index and the packages are fetched first, within
# APT_FETCH_SECONDS (240 by default); when that runs out, or apt fails, the
# first mirror of the runner's list (APT_MIRRORS_FILE, GitHub's
# /etc/apt/apt-mirrors.txt) is dropped, or, without such a list, the Azure
# mirror in the sources is replaced by archive.ubuntu.com, and the fetch
# starts again. The third try has no time limit (the job's own limit bounds
# it), and then the fetched packages are installed. Packages fetched before
# a switch stay in apt's cache.
#
# A source outside Ubuntu that the runner image lists, such as
# packages.microsoft.com, can fail the index on its own (a 403 on
# 20 December 2026 failed the fuzz job, and dropping two good Ubuntu
# mirrors did not help). The packages installed here all come from Ubuntu,
# so when apt names such a source as failed, its file in APT_SOURCES_DIR
# (/etc/apt/sources.list.d) is turned off for the job instead, and the
# Ubuntu mirrors stay as they were (CI-123).
#
# Usage: scripts/apt_install.sh [APT-GET OPTIONS] PACKAGE...
#   for example scripts/apt_install.sh --no-install-recommends ardour ninja-build
# Each option must be one word: an option whose value is a separate word
# (-o NAME=VALUE, -t SUITE) would be read as a package.

set -euo pipefail
# An empty array is expanded as ${name[@]+"${name[@]}"}: under set -u, the
# Bash 3.2 that macOS supplies (where contributors run tests/apt_install_tests.py)
# calls a plain "${name[@]}" of an empty array unbound.

limit=${APT_FETCH_SECONDS:-240}
mirrors=${APT_MIRRORS_FILE:-/etc/apt/apt-mirrors.txt}
sources_dir=${APT_SOURCES_DIR:-/etc/apt/sources.list.d}
update_log=$(mktemp)
trap 'rm -f "$update_log"' EXIT
options=()
packages=()
for argument in "$@"; do
  case $argument in
    -*) options+=("$argument") ;;
    *) packages+=("$argument") ;;
  esac
done
if ((${#packages[@]} == 0)); then
  echo "Usage: $0 [APT-GET OPTIONS] PACKAGE..." >&2
  exit 2
fi

# Retries on a failed request, and a connection that sends nothing for 30 s
# counts as failed.
apt=(apt-get -o Acquire::Retries=3 -o Acquire::http::Timeout=30 -o Acquire::https::Timeout=30)

switch_mirror() {
  if [[ -f $mirrors ]] && (($(grep -c . "$mirrors") > 1)); then
    local dropped
    dropped=$(grep -m 1 . "$mirrors")
    echo "::warning::Dropping the Ubuntu mirror ${dropped%%[[:space:]]*} for this job (CI-99)."
    grep . "$mirrors" | tail -n +2 | sudo tee "$mirrors.next" >/dev/null
    sudo mv "$mirrors.next" "$mirrors"
  else
    echo "::warning::Using archive.ubuntu.com in place of azure.archive.ubuntu.com for this job (CI-99)."
    local sources=()
    for file in /etc/apt/sources.list /etc/apt/sources.list.d/*.list /etc/apt/sources.list.d/*.sources; do
      [[ -f $file ]] && sources+=("$file")
    done
    if ((${#sources[@]})); then
      sudo sed -i 's|azure\.archive\.ubuntu\.com|archive.ubuntu.com|g' "${sources[@]}"
    fi
  fi
}

# Turns off, for this job, each file in the sources folder that names a host
# outside ubuntu.com that apt's last update could not fetch from; true if it
# turned any off. apt ignores a file ending in .disabled. Every workflow runs
# this script before the newest-compiler action adds apt.llvm.org, so no
# source it turns off is one a caller installs from.
drop_failing_sources() {
  local host pattern file dropped=1
  while read -r host; do
    [[ -n $host && ! $host =~ (^|\.)ubuntu\.com$ ]] || continue
    # The host whole, whether a path, a port, a space or the line's end
    # follows it: a source may name a repository without a trailing slash.
    pattern="://$(printf '%s' "$host" | sed 's/\./\\./g')([:/[:space:]]|\$)"
    for file in "$sources_dir"/*.list "$sources_dir"/*.sources; do
      if [[ -f $file ]] && grep -q -i -E "$pattern" "$file"; then
        echo "::warning::apt could not fetch from $host, a source outside Ubuntu that these packages do not need; turning off ${file##*/} for this job (CI-123)."
        sudo mv "$file" "$file.disabled"
        dropped=0
      fi
    done
  done < <(sed -n -E 's|.*Failed to fetch https?://([^/: ]+).*|\1|p' "$update_log" | sort -u)
  return "$dropped"
}

fetch() {
  # sudo runs timeout, not the other way round: Ubuntu 22.04's sudo ignores a
  # signal from its own process group, so a timeout around it killed only
  # sudo, and apt-get went on in the background holding apt's lock, which
  # failed every later try (28 December 2026, CI-145).
  local bound=()
  if (($1 > 0)); then
    bound=(timeout --kill-after=10 "$1")
  fi
  # The log is kept only when the update fails, so that a warning from an
  # update that succeeded never turns a source off after a later failure.
  sudo ${bound[@]+"${bound[@]}"} "${apt[@]}" update 2>&1 | tee "$update_log" || return
  : >"$update_log"
  sudo ${bound[@]+"${bound[@]}"} "${apt[@]}" install -y --download-only ${options[@]+"${options[@]}"} "${packages[@]}"
}

for attempt in 1 2 3; do
  seconds=$limit
  if ((attempt == 3)); then
    seconds=0
  fi
  started=$SECONDS
  fetch "$seconds" && break
  status=$?
  if ((attempt == 3)); then
    echo "::error::apt could not fetch ${packages[*]} in three tries (exit $status)."
    exit "$status"
  fi
  if ((status == 124 || status == 137)); then
    reason="did not finish within ${limit} s"
  else
    reason="failed (exit $status) after $((SECONDS - started)) s"
  fi
  if drop_failing_sources; then
    echo "::warning::apt's fetch of ${packages[*]} $reason, try $attempt of 3; trying again without that source."
  else
    echo "::warning::apt's fetch of ${packages[*]} $reason, try $attempt of 3; switching the Ubuntu mirror."
    switch_mirror
  fi
done
sudo "${apt[@]}" install -y ${options[@]+"${options[@]}"} "${packages[@]}"
