/// @file svf_cuts_support.h
/// @brief What the battery of the state-variable filter's cuts shares: a cut's spec, the corners a format
/// makes each order at, and a control's word of a corner.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TESTS_SVF_CUTS_SUPPORT_H
#define CATENAE_TESTS_SVF_CUTS_SUPPORT_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

#include "catenae/sample_format.h"
#include "catenae/svf_controlled_design.h"
#include "catenae/svf_design.h"
#include "cuts_support.h"

namespace svf_cuts_support {

    inline constexpr std::array<catenae::svf_response, 2> k_responses = {catenae::svf_response::lowpass,
                                                                         catenae::svf_response::highpass};

    template <typename S>
    using real_of = typename catenae::svf_spec<S>::real;

    /// A cut's spec: its corner in cycles per sample, which of the two, and its order.
    template <typename S>
    constexpr catenae::svf_spec<S> cut(double corner, catenae::svf_response response, std::uint32_t order) {
        return catenae::svf_spec<S>{}
            .with_frequency(static_cast<real_of<S>>(corner))
            .with_response(response)
            .with_order(order);
    }

    /// The highest corner S makes both cuts of `order` at: its format's, but for q15's three highest orders.
    template <typename S>
    double highest_corner(std::uint32_t order) {
        if (std::is_same<S, catenae::q15>::value && order > 5) {
            return order == 6 ? 0.4895 : (order == 7 ? 0.4888 : 0.4881);
        }
        return static_cast<double>(catenae::svf_max_frequency<S>);
    }

    /// `count` corners from S's lowest to the highest it makes `order` at, evenly spaced in the log of the
    /// tangent, the two ends exactly the format's, but for a fixed-point format's lowest on an emulated core.
    template <typename S>
    std::vector<real_of<S>> corners_of(std::size_t count, std::uint32_t order) {
        using real = real_of<S>;
#if defined(CATENAE_TEST_EMULATED) // where a fixed-point design at its lowest corner counts its sums for seconds
        const real low =
            catenae::format_traits<S>::is_fixed_point ? static_cast<real>(0.005) : catenae::svf_min_frequency<S>;
#else
        const real low = catenae::svf_min_frequency<S>;
#endif
        const real        high = static_cast<real>(highest_corner<S>(order));
        const double      from = std::log(std::tan(cuts_support::k_pi * static_cast<double>(low)));
        const double      to   = std::log(std::tan(cuts_support::k_pi * static_cast<double>(high)));
        std::vector<real> at;
        for (std::size_t i = 0; i < count; ++i) {
            const double turn = static_cast<double>(i) / static_cast<double>(count - 1);
            const auto   f    = static_cast<real>(std::atan(std::exp(from + (to - from) * turn)) / cuts_support::k_pi);
            at.push_back(i == 0 ? low : (i + 1 == count ? high : std::min(high, std::max(low, f))));
        }
        return at;
    }

    template <typename S>
    using control_word = catenae::detail::svf_control_t<S>;

    /// The control of a corner: twice it, of Nyquist, in S or as a q31 word.
    template <typename S>
    control_word<S> control_of(double corner) {
        if constexpr (std::is_floating_point<control_word<S>>::value) {
            return static_cast<control_word<S>>(2.0 * corner);
        }
        else {
            return static_cast<control_word<S>>(std::nearbyint(2.0 * corner * 2147483648.0));
        }
    }

    /// The corner a control is of.
    template <typename S>
    double corner_of(control_word<S> at) {
        return static_cast<double>(at) * (std::is_floating_point<control_word<S>>::value ? 0.5 : 0x1p-32);
    }

} // namespace svf_cuts_support

#endif // CATENAE_TESTS_SVF_CUTS_SUPPORT_H
