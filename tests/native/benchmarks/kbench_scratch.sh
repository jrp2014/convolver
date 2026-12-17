#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Scratch (not for main): time direct() of main against this commit with each
# build's convolver_kernel_benchmark --direct, alternating, 7 rounds.
# Usage: run.sh LABEL SET_FLAG [cmake options...]
set -euo pipefail
label=$1 set_flag=$2
shift 2
git worktree add -q ../main origin/main
for v in main branch; do
  src=.
  [[ $v == main ]] && src=../main
  cmake -S "$src" -B "../build-$v" -DCMAKE_BUILD_TYPE=Release -DCONVOLVER_FFT_BACKEND=OOURA \
    -DCONVOLVER_BUILD_IO=OFF -DCONVOLVER_LEGACY_TESTS=OFF -DCONVOLVER_BUILD_BENCHMARKS=ON "$@" > /dev/null
  grep -m1 -E 'CMAKE_CXX_COMPILER:' "../build-$v/CMakeCache.txt" || true
  cmake --build "../build-$v" --config Release --parallel --target convolver_kernel_benchmark > /dev/null
done
bin() { find "../build-$1" -type f \( -name convolver_kernel_benchmark -o -name convolver_kernel_benchmark.exe \) | head -1; }
main_bin=$(bin main) branch_bin=$(bin branch)
out=../kbench-$label.csv
echo "label,version,taps,frames,round,ns" > "$out"
for r in 1 2 3 4 5 6 7; do
  for taps in 16 32 64 128; do
    for frames in 64 33 63 1; do
      for v in main branch; do
        b=$main_bin
        [[ $v == branch ]] && b=$branch_bin
        # shellcheck disable=SC2086
        ns=$("$b" --direct "$taps" "$frames" 0.1 $set_flag | tail -1 | cut -d, -f4 | tr -d '\r')
        echo "$label,$v,$taps,$frames,$r,$ns" >> "$out"
      done
    done
  done
done
cat "$out"
python3 - "$out" <<'PY'
import collections, csv, sys
d = collections.defaultdict(list)
for row in csv.DictReader(open(sys.argv[1])):
    d[(int(row["taps"]), int(row["frames"]), row["version"])].append(float(row["ns"]))
for frames in (64, 33, 63, 1):
    cells = []
    for taps in (16, 32, 64, 128):
        a, b = min(d[(taps, frames, "main")]), min(d[(taps, frames, "branch")])
        cells.append(f"{taps}: {a:.0f} -> {b:.0f} ns ({100 * (b / a - 1):+.1f}%)")
    print(f"SUMMARY frames {frames}: " + "; ".join(cells))
PY
