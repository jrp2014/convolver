#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# PERF-79. Linux only. See docs/develop/fft-measurements.md for dependencies.
# sh tests/native/benchmarks/run_zita.sh > results.csv
set -eu
root=$(cd "$(dirname "$0")/../../.." && pwd)
build=${BUILD_DIR:-$root/build-zita}
mkdir -p "$build"
build=$(cd "$build" && pwd)
pffft=${CONVOLVER_PFFFT_SOURCE_DIR:-$build/deps/pffft}
if [ ! -f "$pffft/.convolver-source.json" ]; then
    python3 "$root/scripts/release/sources.py" --latest --version pffft=1.3.2 --fetch \
        --cache "$build/archives" --destination "$build/deps" pffft >&2
fi
# PERF-68: compare two revisions of the production PFFFT backend against
# the same Zita build. Use a separate tree so CMake never changes source
# directories when this runner switches modes.
first=FFTW
if [ -n "${BEFORE_SOURCE:-}" ]; then first=Before; fi
for variant in "$first" PFFFT; do
    backend=$variant
    source_dir=$root
    if [ "$variant" = Before ]; then
        backend=PFFFT
        source_dir=$BEFORE_SOURCE
    fi
    set -- -DCONVOLVER_FFT_BACKEND="$backend"
    if [ "$backend" = PFFFT ]; then
        set -- "$@" -DCONVOLVER_PFFFT_SOURCE_DIR="$pffft"
    fi
    cmake -S "$source_dir" -B "$build/$variant" -DCMAKE_BUILD_TYPE=Release \
        -DBUILD_TESTING=OFF -DCONVOLVER_BUILD_IO=OFF -DCONVOLVER_BUILD_BENCHMARKS=ON \
        -DCONVOLVER_BENCHMARK_ZITA=ON "$@" >&2
    cmake --build "$build/$variant" --target convolver_zita_benchmark --parallel >&2
done

driver=$build/$first/convolver_zita_benchmark
{
    git -C "$root" rev-parse HEAD
    if [ "$first" = Before ]; then git -C "$BEFORE_SOURCE" rev-parse HEAD; fi
    uname -smr
    grep -m1 'model name' /proc/cpuinfo || true
    ldd "$driver" | grep -E 'fftw|zita'
    if command -v dpkg-query >/dev/null; then
        dpkg-query -W libfftw3-dev libzita-convolver-dev || true
    fi
} >&2
cases=$("$driver" --cases)
echo 'trial,case,inputs,outputs,paths,taps,block,engine,relative_error,prepare_ms,peak_rss_kib,callbacks,p50_us,p99_us,max_us,overruns,late,pace_cpu_pct,offline_cpu_pct,offline_x'
for trial in 1 2 3; do
    # Rotate order so every engine runs first, second and last.
    case $trial in
        1) order="$first Zita PFFFT" ;;
        2) order="Zita PFFFT $first" ;;
        3) order="PFFFT $first Zita" ;;
    esac
    for workload in $cases; do
        for block in 64 256; do
            for engine in $order; do
                if [ "$engine" = Zita ]; then
                    row=$("$driver" zita "$workload" "$block")
                else
                    row=$("$build/$engine/convolver_zita_benchmark" core "$workload" "$block")
                fi
                if [ "$engine" = Before ]; then
                    case "$row" in
                        *,PFFFT,*) row="${row%%,PFFFT,*},Before,${row#*,PFFFT,}" ;;
                        *) echo "Expected PFFFT baseline" >&2; exit 1 ;;
                    esac
                fi
                echo "$trial,$row"
            done
        done
    done
done
