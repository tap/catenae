/// @file direct_pitch.h
/// @brief MuTap's pitch search, each lag's three sums over the window: the oracle the library's
/// search by transform is measured against.
//
// Copyright 2026 Timothy Place
//
// MuTap's `speech_predictor::analyze` (`include/mutap/lpc.h` at c6ce7a7, NOTICE.md), as the
// library's kernel carried it until 12.8 (`src/prewhitening.cpp` at 8ed28b0): for each lag from
// the shortest to the lesser of the longest and half the window, the residual against itself that
// lag before and the power of each, summed over the window, the lag of the largest normalized
// correlation kept where it passes the voicing. The library's search computes the cross terms by
// transform and the powers as prefix and suffix sums (the design's 10.1); this one stays in the
// battery so the old decisions remain reproducible beside the new.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_DIRECT_PITCH_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_DIRECT_PITCH_H

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace catenae_test::cancellers {

    /// What the direct search found: the lag kept (0 where the residual is not voiced) and its
    /// gain, and the largest normalized correlation and its lag, voiced or not.
    template <typename T>
    struct direct_pitch_result {
        std::uint32_t lag;      ///< frames, 0 off
        T             gain;     ///< beta, held within the largest
        std::uint32_t best_lag; ///< the lag of the largest correlation, 0 where none was positive
        T             best;     ///< that correlation
    };


    /// The direct search over n residual values, MuTap's expression for expression.
    template <typename T>
    direct_pitch_result<T> direct_pitch(const T* residual, std::size_t n, std::size_t shortest, std::size_t longest,
                                        T voicing, T largest) {
        direct_pitch_result<T> found{0u, T(0), 0u, T(0)};
        if (n < 2 * shortest) {
            return found;
        }
        const std::size_t last = longest < n / 2 ? longest : n / 2;
        T                 best = T(0);
        for (std::size_t lag = shortest; lag <= last; ++lag) {
            T cross = T(0);
            T now   = T(0);
            T back  = T(0);
            for (std::size_t i = lag; i < n; ++i) {
                const T x0 = residual[i];
                const T x1 = residual[i - lag];
                cross += x0 * x1;
                now += x0 * x0;
                back += x1 * x1;
            }
            if (!(now > T(0)) || !(back > T(0))) {
                continue;
            }
            const T denominator = std::sqrt(now * back);
            if (!(denominator > T(0))) {
                continue;
            }
            const T rho = cross / denominator;
            if (rho > best) {
                best           = rho;
                found.best_lag = static_cast<std::uint32_t>(lag);
                found.best     = rho;
                if (rho > voicing) {
                    const T beta = cross / back;
                    found.lag    = static_cast<std::uint32_t>(lag);
                    found.gain   = beta < -largest ? -largest : (largest < beta ? largest : beta);
                }
            }
        }
        return found;
    }

} // namespace catenae_test::cancellers

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_DIRECT_PITCH_H
