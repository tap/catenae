/// @file rate_within_a_family.h
/// @brief Rate changes inside one family of rates, each a type: rational's FIR stages and a chain
/// for a recording path, and a recursive half-band with its guard band filter for a monitor path
/// (guide: Changing the rate within a family).
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_EXAMPLES_RATE_WITHIN_A_FAMILY_H
#define CATENAE_EXAMPLES_RATE_WITHIN_A_FAMILY_H

#include <type_traits>

#include "catenae/chain.h"
#include "catenae/guard_band.h"
#include "catenae/iir_halfband.h"
#include "catenae/profile.h"
#include "catenae/ratio.h"
#include "catenae/rational_chain.h"
#include "catenae/resample.h"

namespace example {

    // ANCHOR: family
    // From 48 kHz to three rates of its family. Each is a type: the ratio, the profile and the
    // design are fixed when it compiles, and the design's coefficients are constants in ROM.
    inline constexpr auto to_96k  = catenae::chain(catenae::up2<float, 2>{});                              // 2/1
    inline constexpr auto to_32k  = catenae::chain(catenae::rational<float, 2, catenae::ratio_t<2, 3>>{}); // 2/3
    inline constexpr auto to_192k = catenae::up_by4<float, 2>{}; // up2, then up2 designed at twice the rate

    using to_96k_t  = std::remove_cv_t<decltype(to_96k)>;
    using to_32k_t  = std::remove_cv_t<decltype(to_32k)>;
    using to_192k_t = std::remove_cv_t<decltype(to_192k)>;

    // Exact latencies, in frames at each output rate.
    static_assert(to_96k_t::exact_latency == (catenae::ratio{19, 1}));
    static_assert(to_32k_t::exact_latency == (catenae::ratio{29, 3}));
    static_assert(to_192k_t::exact_latency == (catenae::ratio{47, 1}));
    // ANCHOR_END: family

    // ANCHOR: profile
    // One stage at each of the four profiles: the profile is a type, and so is its table. A
    // phase of the up2 is 16 taps at super_economy and 50 at transparent.
    template <typename Profile>
    using up2_at = catenae::up2<float, 1, Profile>;

    static_assert(up2_at<catenae::super_economy>::row_length() == 16);
    static_assert(up2_at<catenae::economy>::row_length() == 20);
    static_assert(up2_at<catenae::balanced>::row_length() == 24);
    static_assert(up2_at<catenae::transparent>::row_length() == 50);
    // ANCHOR_END: profile

    // ANCHOR: monitor
    // A monitor path from 96 kHz to a 48 kHz device, where delay matters more than phase: the
    // recursive half-band, then at the low rate the guard band filter it asks for.
    inline constexpr auto monitor =
        catenae::iir_down2<float, 2>{} | catenae::guard_band<float, 2, catenae::half_band_kind::nonlinear>{};
    using monitor_t = std::remove_cv_t<decltype(monitor)>;

    // A recursion delays each frequency its own way, so its latency is a nominal one, not exact.
    static_assert(!monitor_t::has_exact_latency);
    // ANCHOR_END: monitor

    /// The FIR path the monitor stands in for: the half-band down at economy.
    inline constexpr auto fir_monitor = catenae::chain(catenae::down2<float, 2>{});
    using fir_monitor_t               = std::remove_cv_t<decltype(fir_monitor)>;
    static_assert(fir_monitor_t::exact_latency == (catenae::ratio{19, 2}));

} // namespace example

#endif // CATENAE_EXAMPLES_RATE_WITHIN_A_FAMILY_H
