// The lead's check for the audit of docs/design/fft_lengths.md, finding 13: Kaiser's argument
// 1 - t^2, t = 2i/n - 1, as src/window.cpp computes it in double, against the exact 4 i (n - i) / n^2.
// At a power of two t is exact; at a length with a factor 3 or 5 it is rounded, and the argument's
// relative error grows toward the window's edges.
//
// Copyright 2026 Timothy Place

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <initializer_list>
#include <quadmath.h>

int main() {
    for (std::size_t n : {512u, 960u, 1024u, 1920u, 7680u, 8192u}) {
        double worst = 0.0;
        std::size_t at = 0;
        for (std::size_t i = 1; i <= n / 2; ++i) {
            const double t   = 2.0 * static_cast<double>(i) / static_cast<double>(n) - 1.0;
            const double arg = 1.0 - t * t;
            const __float128 exact = static_cast<__float128>(4.0) * static_cast<__float128>(i)
                                     * static_cast<__float128>(n - i)
                                     / (static_cast<__float128>(n) * static_cast<__float128>(n));
            const double ulp  = std::ldexp(1.0, std::ilogb(static_cast<double>(exact)) - 52);
            const double err  = static_cast<double>(fabsq(static_cast<__float128>(arg) - exact)) / ulp;
            if (err > worst) {
                worst = err;
                at    = i;
            }
        }
        std::printf("kaiser: n = %5zu: the argument 1 - t^2 within %8.1f ulps of 4 i (n - i) / n^2 (worst at i = %zu)\n",
                    n, worst, at);
    }
    return 0;
}
