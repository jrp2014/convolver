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
for backend in FFTW PFFFT; do
    set -- -DCONVOLVER_FFT_BACKEND="$backend"
    if [ "$backend" = PFFFT ]; then
        set -- "$@" -DCONVOLVER_PFFFT_SOURCE_DIR="$pffft"
    fi
    cmake -S "$root" -B "$build/$backend" -DCMAKE_BUILD_TYPE=Release \
        -DBUILD_TESTING=OFF -DCONVOLVER_BUILD_IO=OFF -DCONVOLVER_BUILD_BENCHMARKS=ON \
        -DCONVOLVER_BENCHMARK_ZITA=ON "$@" >&2
    cmake --build "$build/$backend" --target convolver_zita_benchmark --parallel "$(getconf _NPROCESSORS_ONLN)" >&2
done

fftw=$build/FFTW/convolver_zita_benchmark
{
    git -C "$root" rev-parse HEAD
    uname -smr
    grep -m1 'model name' /proc/cpuinfo || true
    ldd "$fftw" | grep -E 'fftw|zita'
    if command -v dpkg-query >/dev/null; then
        dpkg-query -W libfftw3-dev libzita-convolver-dev || true
    fi
} >&2
cases=$("$fftw" --cases)
echo 'trial,case,inputs,outputs,paths,taps,block,engine,relative_error,prepare_ms,peak_rss_kib,callbacks,p50_us,p99_us,max_us,overruns,late,pace_cpu_pct,offline_cpu_pct,offline_x'
for trial in 1 2 3; do
    # Rotate order so every engine runs first, second and last.
    case $trial in
        1) order="FFTW Zita PFFFT" ;;
        2) order="Zita PFFFT FFTW" ;;
        3) order="PFFFT FFTW Zita" ;;
    esac
    for workload in $cases; do
        for block in 64 256; do
            for engine in $order; do
                if [ "$engine" = Zita ]; then
                    row=$("$fftw" zita "$workload" "$block")
                else
                    row=$("$build/$engine/convolver_zita_benchmark" core "$workload" "$block")
                fi
                echo "$trial,$row"
            done
        done
    done
done
