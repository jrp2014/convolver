<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PFFFT

Convolver builds the maintained [PFFFT](https://github.com/marton78/pffft)
single-precision transform into its PFFFT backend. The
[build guide](../../../docs/develop/build.md#fft-backend) explains how a fresh
build selects the newest stable release and how to reproduce an offline build.

The release record next to the unpacked source (`.convolver-source.json`)
gives its version, tag, peeled Git revision, archive URL and SHA-256.
Convolver compiles upstream's `src/pffft.c` and `src/pffft_common.c` and
their headers directly. The double-precision FFT, fast convolution, examples
and upstream test programs are separate from the core library.
The same source directory supplies the allocation-failure test and the
licence notices installed as `licenses/PFFFT.txt`.

The [backend guide](../../../docs/develop/fft-backends.md#pffft-on-linux-and-windows)
describes the adapter, SIMD choices, Ooura fallback, allocation behaviour and
numerical tests. A new release can change the FFT without a Convolver commit.
When checking one, run the PFFFT build's full CTest suite and inspect the
upstream transform for allocation and writable global state. The engine's
C++ allocation guard does not intercept C allocations.
