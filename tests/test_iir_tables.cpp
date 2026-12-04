/// @file test_iir_tables.cpp
/// @brief The generated recursive designs against their pins (CAT-IIR-TABLES-001, 002).
//
// Copyright 2026 Timothy Place
//
// DspTap pinned its constexpr designs as FNV-1a-64 fingerprints over their values' bit patterns, a
// byte at a time (DspTap's tests/test_iir_constexpr.cpp and tests/support/iir_constexpr_pins.h at
// 4b30a02); the pins below are its rows for the designs catenae tabulates, carried as data. The
// generator computes these designs on the host where DspTap evaluated them at compile time, so a
// match says the two give the same bits.
//
// The third-bands' pins are catenae's own (D56): no other library has these designs, so each was
// recorded from this battery's output when the designer was written, and says since that the
// generator, on whatever host, still finds the same bits. What the bits are worth is measured
// beside them: the response of the coefficients as the table holds them, on the stopband.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <ios>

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

    /// The fold of a design's allpass coefficients, in the order its table holds them.
    template <typename Design>
    std::uint64_t allpass_fingerprint() {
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
        return {{allpass_fingerprint<catenae::nonlinear_halfband_design<A, N, D, 1>>(),
                 allpass_fingerprint<catenae::nonlinear_halfband_design<A, N, D, 2>>(),
                 allpass_fingerprint<catenae::nonlinear_halfband_design<A, N, D, 4>>(),
                 allpass_fingerprint<catenae::nonlinear_halfband_design<A, N, D, 8>>()}};
    }

    // Verifies CAT-IIR-TABLES-001.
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

    template <unsigned A, unsigned N, unsigned D>
    std::array<std::uint64_t, 4> thirdbands() {
        return {{allpass_fingerprint<catenae::nonlinear_thirdband_design<A, N, D, 1>>(),
                 allpass_fingerprint<catenae::nonlinear_thirdband_design<A, N, D, 2>>(),
                 allpass_fingerprint<catenae::nonlinear_thirdband_design<A, N, D, 4>>(),
                 allpass_fingerprint<catenae::nonlinear_thirdband_design<A, N, D, 8>>()}};
    }

    /// A third-band's table as values, so what measures one is compiled once.
    struct thirdband_table {
        const double*              coefficients;
        std::size_t                count;
        std::array<std::size_t, 3> split;
        double                     f_pass;
        double                     stopband_db;
    };

    template <typename Design>
    thirdband_table table_of() {
        return {Design::coefficients.data(), Design::count, Design::split, Design::f_pass, Design::stopband_db};
    }

    /// The largest |H| of a third-band, in dB, on points uniform over its stopband 1/3 +- f_pass,
    /// both ends included: H(z) = 1/3 sum_k z^-k A_k(z^3), from the coefficients as written.
    double thirdband_stopband_db(const thirdband_table& t, std::size_t points) {
        const double pi   = 3.141592653589793238462643383279502884;
        double       peak = 0.0;
        for (std::size_t j = 0; j < points; ++j) {
            const double f =
                1.0 / 3.0 - t.f_pass + 2.0 * t.f_pass * static_cast<double>(j) / static_cast<double>(points - 1);
            const std::complex<double> wi = std::polar(1.0, -6.0 * pi * f);
            std::complex<double>       h  = 0.0;
            std::size_t                at = 0;
            for (std::size_t k = 0; k < 3; ++k) {
                std::complex<double> path = std::polar(1.0, -2.0 * pi * f * static_cast<double>(k));
                for (std::size_t i = 0; i < t.split[k]; ++i) {
                    path *= (t.coefficients[at] + wi) / (1.0 + t.coefficients[at] * wi);
                    ++at;
                }
                h += path;
            }
            peak = std::max(peak, std::abs(h) / 3.0);
        }
        return 20.0 * std::log10(peak);
    }

    /// What a third-band's table says of itself, and what its coefficients measure.
    void expect_thirdband(const thirdband_table& t, double attenuation_db, unsigned divisor) {
        SCOPED_TRACE(testing::Message() << "divisor " << divisor);
        EXPECT_EQ(t.split[0] + t.split[1] + t.split[2], t.count);
        // Dealt in turn, so no path is more than a section longer than a later one.
        EXPECT_GE(t.split[0], t.split[1]);
        EXPECT_GE(t.split[1], t.split[2]);
        EXPECT_LE(t.split[0], t.split[2] + 1);
        // Each path's coefficients ascend, inside (0, 1).
        std::size_t at = 0;
        for (std::size_t k = 0; k < 3; ++k) {
            for (std::size_t i = 0; i < t.split[k]; ++i) {
                EXPECT_GT(t.coefficients[at], i == 0 ? 0.0 : t.coefficients[at - 1]);
                EXPECT_LT(t.coefficients[at], 1.0);
                ++at;
            }
        }
        // The generator's margin, on the table's own number and on the battery's measurement: 2001
        // points see a ripple's top to well inside the tolerance.
        EXPECT_LE(t.stopband_db, -(attenuation_db + 1.0));
        const double measured = thirdband_stopband_db(t, 2001);
        EXPECT_LE(measured, -(attenuation_db + 1.0));
        EXPECT_NEAR(measured, t.stopband_db, 0.01);
    }

    template <unsigned A, unsigned N, unsigned D>
    void expect_thirdbands(const char* profile) {
        SCOPED_TRACE(profile);
        const auto attenuation_db = static_cast<double>(A);
        expect_thirdband(table_of<catenae::nonlinear_thirdband_design<A, N, D, 1>>(), attenuation_db, 1);
        expect_thirdband(table_of<catenae::nonlinear_thirdband_design<A, N, D, 2>>(), attenuation_db, 2);
        expect_thirdband(table_of<catenae::nonlinear_thirdband_design<A, N, D, 4>>(), attenuation_db, 4);
        expect_thirdband(table_of<catenae::nonlinear_thirdband_design<A, N, D, 8>>(), attenuation_db, 8);
    }

    // Verifies CAT-IIR-TABLES-002.
    TEST(iir_tables, NonlinearThirdBandsReproduceTheirPins) {
        // catenae's own: the four profiles at the divisors 1, 2, 4 and 8.
        constexpr std::uint64_t pins[4][4] = {
            {0x6da259bbd794e52aULL, 0x692c255b5cc322c6ULL, 0xde143836b4a62913ULL, 0x421e29ad03fd47eeULL},
            {0x0628acf73fe4af37ULL, 0x9ae904553fff54e2ULL, 0x28df9b44a967e293ULL, 0xb457566c1f2bd6f1ULL},
            {0x1c275fe18eaeb012ULL, 0xff5366c2ef8e9390ULL, 0x745e3fd76edc7818ULL, 0x5e097b5117c1abb7ULL},
            {0x463881828fc46621ULL, 0x2d62ad86c718d617ULL, 0x87c720802409d6b4ULL, 0x5590cf1f6c3e44f5ULL},
        };
        const std::array<std::uint64_t, 4> got[4] = {thirdbands<70, 1, 3>(), thirdbands<70, 3, 8>(),
                                                     thirdbands<70, 19, 48>(), thirdbands<120, 5, 12>()};
        for (std::size_t p = 0; p < 4; ++p) {
            for (std::size_t d = 0; d < 4; ++d) {
                EXPECT_EQ(got[p][d], pins[p][d])
                    << "profile " << p << ", divisor " << (1U << d) << std::hex << " 0x" << got[p][d];
            }
        }
    }

    // Verifies CAT-IIR-TABLES-002.
    TEST(iir_tables, NonlinearThirdBandsHoldTheirAttenuation) {
        expect_thirdbands<70, 1, 3>("super_economy");
        expect_thirdbands<70, 3, 8>("economy");
        expect_thirdbands<70, 19, 48>("balanced");
        expect_thirdbands<120, 5, 12>("transparent");
    }

    // Verifies CAT-IIR-TABLES-001.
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
