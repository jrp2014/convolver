#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Keeps what the overnight fuzz campaigns found, for the next night to start
# from (CI-109): each target's corpus is merged by its own fuzzer into the
# smallest set of inputs that reaches the same coverage (libFuzzer's
# -merge=1), and that set is bounded in size, so the kept corpus cannot grow
# without limit. When the merged set is over the bound, its largest inputs
# are dropped until it fits, and the script says how many. The fuzz workflow's
# overnight job runs it after fuzz_campaigns.sh; tests/fuzz/scheduler_tests.py
# tests it with stand-in fuzzers. See docs/develop/testing.md#overnight-fuzzing.
set -u
usage() {
  cat <<'USAGE'
Usage: scripts/fuzz_keep_corpus.sh [--build DIR] [--output DIR] [--kept DIR]
                                   [--max-kib N] TARGET...
  --build DIR    folder holding the fuzz_TARGET programs (default build-fuzz)
  --output DIR   fuzz_campaigns.sh's output, whose corpus/TARGET folders are
                 merged (default fuzz-out)
  --kept DIR     where each target's kept corpus goes, as DIR/TARGET; it is
                 replaced only once the merge has worked (default fuzz-kept)
  --max-kib N    the largest a target's kept corpus may be, in KiB (default 8192)
USAGE
}
needs_value() {
  if [ $# -lt 2 ] || [ -z "$2" ]; then
    echo "error: $1 needs a value" >&2
    usage >&2
    exit 2
  fi
}
build='build-fuzz'
output='fuzz-out'
kept='fuzz-kept'
max_kib=8192
while [ $# -gt 0 ]; do
  case $1 in
    --build) needs_value "$@"; build=$2; shift 2 ;;
    --output) needs_value "$@"; output=$2; shift 2 ;;
    --kept) needs_value "$@"; kept=$2; shift 2 ;;
    --max-kib) needs_value "$@"; max_kib=$2; shift 2 ;;
    -h | --help) usage; exit 0 ;;
    --) shift; break ;;
    -*) echo "error: unknown option $1" >&2; usage >&2; exit 2 ;;
    *) break ;;
  esac
done
if [ $# -eq 0 ]; then
  echo "error: name at least one target" >&2
  usage >&2
  exit 2
fi
if ! [[ $max_kib =~ ^[1-9][0-9]*$ ]]; then
  echo "error: --max-kib must be a whole number, 1 or more, not '$max_kib'" >&2
  exit 2
fi
max_bytes=$((max_kib * 1024))
# ASan's quarantine bound, as the campaigns set it (fuzz_campaigns.sh, CI-137).
export ASAN_OPTIONS="quarantine_size_mb=64${ASAN_OPTIONS:+:$ASAN_OPTIONS}"
mkdir -p "$kept" || exit 1
status=0
for target in "$@"; do
  corpus="$output/corpus/$target"
  merged="$kept/$target.merging"
  if [ ! -d "$corpus" ]; then
    echo "error: $target: no corpus folder $corpus" >&2
    status=1
    continue
  fi
  rm -rf "$merged"
  mkdir -p "$merged" || exit 1
  # The same limits as the campaigns (fuzz_campaigns.sh).
  if ! "$build/fuzz_$target" -merge=1 -max_len=65536 -timeout=2 -rss_limit_mb=512 \
    "$merged" "$corpus" > "$output/$target.merge.log" 2>&1; then
    echo "error: $target: the merge failed, so the kept corpus is unchanged; its last lines:" >&2
    tail -n 20 "$output/$target.merge.log" >&2
    rm -rf "$merged"
    status=1
    continue
  fi
  # Each input's size and name (libFuzzer names merged inputs by their
  # SHA-1, so a name has no spaces); then drop the largest, ties by name,
  # until the set fits the bound.
  sizes=$(for file in "$merged"/*; do
    [ -f "$file" ] && printf '%s %s\n' "$(wc -c < "$file")" "${file##*/}"
  done)
  total=0
  count=0
  while read -r size _; do
    [ -n "$size" ] || continue
    total=$((total + size))
    count=$((count + 1))
  done <<< "$sizes"
  dropped=0
  if [ "$total" -gt "$max_bytes" ]; then
    while read -r size name; do
      [ "$total" -gt "$max_bytes" ] || break
      rm -f -- "$merged/$name"
      total=$((total - size))
      dropped=$((dropped + 1))
    done < <(sort -k1,1nr -k2,2 <<< "$sizes")
  fi
  rm -rf "${kept:?}/$target"
  mv "$merged" "$kept/$target" || exit 1
  line="$target: kept $((count - dropped)) inputs, $(((total + 1023) / 1024)) KiB"
  if [ "$dropped" -gt 0 ]; then
    echo "::warning title=Fuzz corpus over its bound::$line; dropped the $dropped largest to stay within $max_kib KiB"
  else
    echo "$line (bound $max_kib KiB)"
  fi
done
exit "$status"
