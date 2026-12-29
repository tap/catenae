// Copyright 2026 Timothy Place

/// @file refused.cpp
/// @brief Five multibands that must not compile, one a build: AUDIT_CASE chooses the band that is at
/// fault. checks.sh counts each compiler's errors.
///
/// Throwaway (docs/sketches/multiband/audit).

#include "catenae/catenae.h"
#include "sketch/multiband.h"

namespace {

    using catenae::gain;

#if AUDIT_CASE == 1 // a latency of a half frame
    constexpr std::size_t channels = 2;
    using band                     = catenae::fir<float, 2, 32>;
#elif AUDIT_CASE == 2 // a band that gives its frames in groups
    constexpr std::size_t channels = 1;
    using band                     = catenae::fft_fir<float, 1, 65, 64>;
#elif AUDIT_CASE == 3 // a band at twice the rate
    constexpr std::size_t channels = 1;
    using band                     = catenae::up2<float, 1>;
#elif AUDIT_CASE == 4 // a band that writes planar channels
    constexpr std::size_t channels = 2;
    using band                     = catenae::deinterleave<float, 2>;
#else                 // a band of another format
    constexpr std::size_t channels = 2;
    using band                     = gain<double, 2>;
#endif
    using split = sketch::crossover<float, channels, 2, 4, sketch::redesign::steps>;

} // namespace


auto made(const split& crossover, const gain<float, channels>& level, const band& other) {
    return sketch::multiband_of(crossover, level, other);
}
