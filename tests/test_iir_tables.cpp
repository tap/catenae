/// @file test_iir_tables.cpp
/// @brief The generated recursive designs against their pins (CAT-IIR-TABLES-001).
//
// Copyright 2026 Timothy Place
//
// DspTap pinned its constexpr designs as FNV-1a-64 fingerprints over their values' bit patterns, a
// byte at a time (DspTap's tests/test_iir_constexpr.cpp and tests/support/iir_constexpr_pins.h at
// 4b30a02); the pins below are its rows for the designs catenae tabulates, carried as data. The
// generator computes these designs on the host where DspTap evaluated them at compile time, so a
// match says the two give the same bits.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include <gtest/gtest.h>

#include "catenae/iir_tables.h"

namespace {

    /// FNV-1a-64, a byte at a time from the least significant: DspTap's fold for these pins.
    struct fnv {
        std::uint64_t h = 0xcbf29ce484222325ULL;

        void add(double v) {
            std::uint64_t bits = 0;
            std::memcpy(&bits, &v, sizeof bits);
            for (unsigned b = 0; b < 8U; ++b) {
                h ^= (bits >> (8U * b)) & 0xffU;
                h *= 0x100000001b3ULL;
            }
        }
    };

    template <typename Design>
    std::uint64_t halfband_fingerprint() {
        fnv f;
        for (std::size_t i = 0; i < Design::count; ++i) {
            f.add(Design::coefficients[i]);
        }
        return f.h;
    }

    template <typename Design>
    std::uint64_t cheby2_fingerprint() {
        fnv f;
        for (std::size_t i = 0; i < 5 * Design::count; ++i) {
            f.add(Design::sections[i]);
        }
        f.add(Design::stop_edge);
        return f.h;
    }

    template <unsigned A, unsigned N, unsigned D>
    std::array<std::uint64_t, 4> halfbands() {
        return {{halfband_fingerprint<catenae::nonlinear_halfband_design<A, N, D, 1>>(),
                 halfband_fingerprint<catenae::nonlinear_halfband_design<A, N, D, 2>>(),
                 halfband_fingerprint<catenae::nonlinear_halfband_design<A, N, D, 4>>(),
                 halfband_fingerprint<catenae::nonlinear_halfband_design<A, N, D, 8>>()}};
    }

    // @relation(CAT-IIR-TABLES-001, scope=function)
    TEST(iir_tables, NonlinearHalfBandsReproduceTheirPins) {
        // DspTap's k_halfband rows: the four profiles at the divisors 1, 2, 4 and 8.
        constexpr std::uint64_t pins[4][4] = {
            {0xdf6e7799f934fb14ULL, 0x24fb0306bbe599c8ULL, 0x4dd97b29f692a952ULL, 0x196d51279d529ddbULL},
            {0xa7cefbc947484d09ULL, 0x9af13003a0a455b0ULL, 0x2c0485b6e1d3a814ULL, 0x5b3bcdbc3e45c53aULL},
            {0xe6d3c45170533a22ULL, 0x5a88c1e7ed669101ULL, 0xcf9f55bbc7b488dbULL, 0xeb14d3121acc4c4bULL},
            {0xa35ef103f21ccc43ULL, 0xcfb8af6358f92cfbULL, 0x619118ebcba7d08bULL, 0x0b43cfcc5743a176ULL},
        };
        const std::array<std::uint64_t, 4> got[4] = {halfbands<70, 1, 3>(), halfbands<70, 3, 8>(),
                                                     halfbands<70, 19, 48>(), halfbands<120, 5, 12>()};
        for (std::size_t p = 0; p < 4; ++p) {
            for (std::size_t d = 0; d < 4; ++d) {
                EXPECT_EQ(got[p][d], pins[p][d]) << "profile " << p << ", divisor " << (1U << d);
            }
        }
    }

    // @relation(CAT-IIR-TABLES-001, scope=function)
    TEST(iir_tables, GuardBandChebyshevReproducesItsPins) {
        // DspTap's k_cheby2 rows at the orders the guard band settings take.
        EXPECT_EQ((cheby2_fingerprint<catenae::guard_band_cheby2_design<70, 1, 3, 5>>()), 0x4c3ebe62135d4918ULL);
        EXPECT_EQ((cheby2_fingerprint<catenae::guard_band_cheby2_design<70, 1, 3, 7>>()), 0x773e7395bae775edULL);
        EXPECT_EQ((cheby2_fingerprint<catenae::guard_band_cheby2_design<70, 3, 8, 7>>()), 0x37476a1ea9497795ULL);
        EXPECT_EQ((cheby2_fingerprint<catenae::guard_band_cheby2_design<70, 19, 48, 7>>()), 0x321d3bd5c6f8bf4fULL);
        EXPECT_EQ((cheby2_fingerprint<catenae::guard_band_cheby2_design<120, 5, 12, 7>>()), 0x4d6371895f4699f2ULL);
        EXPECT_EQ((cheby2_fingerprint<catenae::guard_band_cheby2_design<120, 5, 12, 11>>()), 0xee1782e341f2aa98ULL);
    }

} // namespace
