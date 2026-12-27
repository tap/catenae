/// @file analyzer_support.h
/// @brief What the analyzers' batteries share beside the generic tests
/// (`catenae_test/analyzer_harness.h`): the formats they are typed over, noise and a meter's term.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TESTS_ANALYZER_SUPPORT_H
#define CATENAE_TESTS_ANALYZER_SUPPORT_H

#include <cstddef>
#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/sample_format.h"
#include "catenae_test/analyzer_harness.h"
#include "catenae_test/harness.h"

namespace analyzer_test {

    /// The formats a meter's battery runs in.
    using formats = ::testing::Types<float, double, catenae::q15, catenae::q31, catenae::q4_27>;

    // Every result an analyzer completes, under any split, and their comparison: the generic
    // tests', which an analyzer outside catenae has too.
    using catenae_test::results_of;
    using catenae_test::same_bits;
    using catenae_test::same_results;

    /// Noise in a format's own values, frame after frame.
    template <typename S>
    std::vector<catenae::storage_t<S>> noise(std::size_t values, std::uint32_t seed) {
        catenae_test::signal               s(seed);
        std::vector<catenae::storage_t<S>> v(values);
        for (auto& x : v) {
            x = s.next<catenae::storage_t<S>>();
        }
        return v;
    }

    /// Floor of a / 2^s, for any sign: the test's own, not the library's shift.
    inline std::int64_t floor_shift(std::int64_t a, int s) {
        const std::int64_t d = std::int64_t{1} << s;
        std::int64_t       q = a / d;
        if (a % d != 0 && a < 0) {
            --q;
        }
        return q;
    }

    /// a x b as a meter's term, written out: in the format's own type when it floats, exact for
    /// Q15, and for a 32-bit format rounded half up by `shift` bits.
    template <typename S>
    auto product(catenae::storage_t<S> a, catenae::storage_t<S> b, int shift) {
        if constexpr (catenae::format_traits<S>::is_fixed_point) {
            const std::int64_t p = static_cast<std::int64_t>(a) * static_cast<std::int64_t>(b);
            return shift == 0 ? p : floor_shift(p + (std::int64_t{1} << (shift - 1)), shift);
        }
        else {
            return a * b;
        }
    }

} // namespace analyzer_test

#endif // CATENAE_TESTS_ANALYZER_SUPPORT_H
