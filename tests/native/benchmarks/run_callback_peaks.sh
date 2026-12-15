#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# PERF-68. Supply two directories, each with PFFFT and FFTW build trees.
set -eu
root=$(cd "$(dirname "$0")/../../.." && pwd)
# With --pffft, take the two individual PFFFT build directories
# produced by run_zita.sh in BEFORE_SOURCE mode.
backends="PFFFT FFTW"
if [ "${1:-}" = --pffft ]; then
    backends=PFFFT
    shift
fi
if [ "$#" -ne 2 ]; then
    echo "usage: $0 [--pffft] BEFORE AFTER" >&2
    exit 2
fi
tmp=$(mktemp -d)
trap 'rm -f "$tmp"/before-* "$tmp"/after-* "$tmp"/rows; rmdir "$tmp"' EXIT
for backend in $backends; do
    for revision in before after; do
        build=$1
        if [ "$revision" = after ]; then build=$2; fi
        if [ "$backends" != PFFFT ]; then build=$build/$backend; fi
        "${CXX:-c++}" -std=c++20 -O3 -DNDEBUG -I"$root/include" -I"$root/portable" \
            "$root/tests/native/benchmarks/callback_peaks.cpp" \
            "$build/libconvolver_core.a" -l:libfftw3f.so.3 -pthread \
            -o "$tmp/$revision-$backend"
    done
done
echo 'trial,revision,backend,taps,inputs,outputs,paths,latency,p99,p999,peak_position,ns_frame,hash'
for trial in 0 1 2 3 4; do
    case $trial in
        1|3) order="after before" ;;
        *) order="before after" ;;
    esac
    for backend in $backends; do
        for revision in $order; do
            if [ "$trial" = 0 ]; then
                "$tmp/$revision-$backend" --model > "$tmp/rows"
            else
                "$tmp/$revision-$backend" > "$tmp/rows"
            fi
            sed "s/^/$trial,$revision,/" "$tmp/rows"
        done
    done
done
