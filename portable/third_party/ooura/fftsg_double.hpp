// SPDX-License-Identifier: GPL-2.0-or-later
// Declarations for the double-precision copy of Ooura's fftsg routines, used
// by the response analysis (see fftsg_double.cpp for the copyright and
// permission notice).
#pragma once

namespace convolver::detail::ooura_double {
// As convolver::detail::ooura::rdft (fftsg.hpp), in double precision: a real
// DFT of n (a power of two) points in place. isgn = 1: forward, with
// a[2k] = R[k] = sum a[j] cos(2 pi j k / n), a[2k+1] = I[k] = sum a[j] sin(...)
// for 0 < k < n/2, a[0] = R[0] and a[1] = R[n/2]. ip needs 2 + sqrt(n/2) ints
// with ip[0] = 0 before first use; w needs n/2 doubles.
void rdft(int n, int isgn, double* a, int* ip, double* w);
// The complex DFT of n / 2 points in place, a[2j] and a[2j+1] the parts of
// x[j]: X[k] = sum x[j] exp(2 pi i j k / (n / 2)) for isgn = 1 and with
// exp(-...) for isgn = -1, neither scaled. ip needs 2 + sqrt(n / 2) ints, with
// ip[0] = 0 before first use; w needs n / 4 doubles.
void cdft(int n, int isgn, double* a, int* ip, double* w);
} // namespace convolver::detail::ooura_double
