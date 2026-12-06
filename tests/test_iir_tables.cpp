/// @file test_iir_tables.cpp
/// @brief The generated recursive designs against their pins (CAT-IIR-TABLES-001 to 003).
//
// Copyright 2026 Timothy Place
//
// DspTap pinned its constexpr designs as FNV-1a-64 fingerprints over their values' bit patterns, a
// byte at a time (DspTap's tests/test_iir_constexpr.cpp and tests/support/iir_constexpr_pins.h at
// 4b30a02); the pins below are its rows for the designs catenae tabulates, carried as data. The
// generator computes these designs on the host where DspTap evaluated them at compile time, so a
// match says the two give the same bits.
//
// The third-bands' pins are catenae's own (D57): no other library has these designs, so each was
// recorded from this battery's output when the designer was written, and says since that the
// committed table still holds those bits. That the generator still finds them is the build's check
// (tools/tablegen/check_iir.cmake): of the whole header on x86-64 Linux, and on a Linux host of
// another processor of the designer's own numbers. What the bits are worth is measured beside them: the response of the
// coefficients as the table holds them, on the stopband. The near-linear third-bands' pins say that the committed rows
// (tools/tablegen/iir_thirdband_rows.h, which tools/reference/make_iir_thirdband_rows.py writes) reached the table as
// they were recorded; their stopband, delay and pole radius are measured here from the sections as written.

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

    // @relation(CAT-IIR-TABLES-002, scope=function)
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

    // @relation(CAT-IIR-TABLES-002, scope=function)
    TEST(iir_tables, NonlinearThirdBandsHoldTheirAttenuation) {
        expect_thirdbands<70, 1, 3>("super_economy");
        expect_thirdbands<70, 3, 8>("economy");
        expect_thirdbands<70, 19, 48>("balanced");
        expect_thirdbands<120, 5, 12>("transparent");
    }

    // ---- The near-linear third-bands ----------------------------------------------------------

    /// A near-linear third-band's table as values.
    struct near_linear_table {
        std::size_t                delay;
        std::array<std::size_t, 2> order;
        std::array<std::size_t, 2> pad;
        const double*              sections;
        std::size_t                count;
        double                     f_pass;
        double                     stopband_db;
        double                     delay_deviation;
        double                     pole_radius;
    };

    template <typename Design>
    near_linear_table near_linear_table_of() {
        return {Design::delay,           Design::order,           Design::pad,
                Design::sections.data(), Design::count,           Design::f_pass,
                Design::stopband_db,     Design::delay_deviation, Design::pole_radius};
    }

    /// The fold of a near-linear design: K, the orders and the pads as doubles, then its sections.
    std::uint64_t near_linear_fingerprint(const near_linear_table& t) {
        fnv f;
        f.add(static_cast<double>(t.delay));
        for (std::size_t i = 0; i < 2; ++i) {
            f.add(static_cast<double>(t.order[i]));
            f.add(static_cast<double>(t.pad[i]));
        }
        for (std::size_t i = 0; i < t.count; ++i) {
            f.add(t.sections[i]);
        }
        return f.h;
    }

    /// H at f of the higher rate from the sections as written: 1/3 [w^-K + z^-1 w^-q1 A1(w) + z^-2
    /// w^-q2 A2(w)], w = z^3, A_i its second-order sections (c2 + c1 w^-1 + w^-2) / (1 + c1 w^-1 +
    /// c2 w^-2) and then its first-order one (c1 + w^-1) / (1 + c1 w^-1).
    std::complex<double> near_linear_response(const near_linear_table& t, double f) {
        const double               pi = 3.141592653589793238462643383279502884;
        const std::complex<double> wi = std::polar(1.0, -6.0 * pi * f);
        std::complex<double>       h  = std::polar(1.0, -6.0 * pi * f * static_cast<double>(t.delay));
        std::size_t                at = 0;
        for (std::size_t p = 0; p < 2; ++p) {
            std::complex<double> path = std::polar(1.0, -2.0 * pi * f * static_cast<double>(p + 1 + 3 * t.pad[p]));
            for (std::size_t left = t.order[p]; left > 0;) {
                if (left >= 2) {
                    const double c1 = t.sections[at];
                    const double c2 = t.sections[at + 1];
                    path *= (c2 + c1 * wi + wi * wi) / (1.0 + c1 * wi + c2 * wi * wi);
                    at += 2;
                    left -= 2;
                }
                else {
                    path *= (t.sections[at] + wi) / (1.0 + t.sections[at] * wi);
                    at += 1;
                    left -= 1;
                }
            }
            h += path;
        }
        return h / 3.0;
    }

    /// The largest pole radius of the sections, in path frames, and whether each is stable.
    double near_linear_pole_radius(const near_linear_table& t) {
        double      radius = 0.0;
        std::size_t at     = 0;
        for (std::size_t p = 0; p < 2; ++p) {
            for (std::size_t left = t.order[p]; left > 0;) {
                if (left >= 2) {
                    const double c1   = t.sections[at];
                    const double c2   = t.sections[at + 1];
                    const double disc = c1 * c1 - 4.0 * c2;
                    EXPECT_LT(std::fabs(c2), 1.0) << "section at " << at;
                    EXPECT_LT(std::fabs(c1), 1.0 + c2) << "section at " << at;
                    radius = std::max(radius, disc < 0.0 ? std::sqrt(c2) : 0.5 * (std::fabs(c1) + std::sqrt(disc)));
                    at += 2;
                    left -= 2;
                }
                else {
                    EXPECT_LT(std::fabs(t.sections[at]), 1.0) << "section at " << at;
                    radius = std::max(radius, std::fabs(t.sections[at]));
                    at += 1;
                    left -= 1;
                }
            }
        }
        return radius;
    }

    /// What a near-linear third-band's table says of itself, and what its sections measure.
    void expect_near_linear_thirdband(const near_linear_table& t, double attenuation_db, unsigned divisor) {
        SCOPED_TRACE(testing::Message() << "divisor " << divisor);
        const double pi = 3.141592653589793238462643383279502884;
        EXPECT_EQ(t.order[0] + t.order[1], t.count);
        EXPECT_GE(t.delay, 1u);
        for (std::size_t p = 0; p < 2; ++p) {
            // A path is its allpass alone, or is padded to path 0's delay.
            EXPECT_GE(t.order[p], 1u);
            EXPECT_TRUE(t.pad[p] == 0 || t.pad[p] + t.order[p] == t.delay) << "path " << p + 1;
        }
        // Stable, and the largest radius the table's.
        EXPECT_NEAR(near_linear_pole_radius(t), t.pole_radius, 1e-12);
        EXPECT_LT(t.pole_radius, 0.9995);
        // The stopband, on the table's own number and on the battery's measurement.
        EXPECT_LE(t.stopband_db, -(attenuation_db + 1.0));
        double peak = 0.0;
        for (std::size_t j = 0; j < 2001; ++j) {
            const double f = 1.0 / 3.0 - t.f_pass + 2.0 * t.f_pass * static_cast<double>(j) / 2000.0;
            peak           = std::max(peak, std::abs(near_linear_response(t, f)));
        }
        const double measured = 20.0 * std::log10(peak);
        EXPECT_LE(measured, -(attenuation_db + 1.0));
        EXPECT_NEAR(measured, t.stopband_db, 0.01);
        // The card's two limits: the paths' signs at z^3 = -1 are those that give them.
        EXPECT_NEAR(std::abs(near_linear_response(t, 1.0 / 6.0)), 2.0 / 3.0, 1e-12);
        EXPECT_NEAR(std::abs(near_linear_response(t, 0.5)), 1.0 / 3.0, 1e-12);
        // The delay over the passband, by the phase's central difference: within the table's
        // deviation of 3 K high-rate frames, and somewhere a part in a hundred from it at most.
        const double step = 1e-6;
        double       far  = 0.0;
        for (std::size_t j = 0; j <= 256; ++j) {
            const double               f     = std::max(step, t.f_pass * static_cast<double>(j) / 256.0);
            const std::complex<double> ratio = near_linear_response(t, f + step) / near_linear_response(t, f - step);
            const double               delay = -std::arg(ratio) / (4.0 * pi * step);
            far                              = std::max(far, std::fabs(delay - 3.0 * static_cast<double>(t.delay)));
        }
        EXPECT_LE(far, t.delay_deviation * (1.0 + 1e-6) + 1e-7);
        EXPECT_GE(far, t.delay_deviation * 0.99 - 1e-7);
    }

    template <unsigned A, unsigned N, unsigned D>
    std::array<near_linear_table, 4> near_linear_thirdbands() {
        return {{near_linear_table_of<catenae::near_linear_thirdband_design<A, N, D, 1>>(),
                 near_linear_table_of<catenae::near_linear_thirdband_design<A, N, D, 2>>(),
                 near_linear_table_of<catenae::near_linear_thirdband_design<A, N, D, 4>>(),
                 near_linear_table_of<catenae::near_linear_thirdband_design<A, N, D, 8>>()}};
    }

    // @relation(CAT-IIR-TABLES-003, scope=function)
    TEST(iir_tables, NearLinearThirdBandsReproduceTheirPins) {
        // catenae's own: the four profiles at the divisors 1, 2, 4 and 8.
        constexpr std::uint64_t pins[4][4] = {
            {0x6df9295a59717b35ULL, 0x951109fe342f0906ULL, 0xf2d688d0d968a694ULL, 0x96232b35f22a0c8aULL},
            {0x933098f57f85b89eULL, 0xd1af7429a7dbb6a1ULL, 0xfc73022c85677e90ULL, 0x5c93c83ac9832456ULL},
            {0x470cc5fb18adf1e8ULL, 0x704ad5e5ca2e7b43ULL, 0x9b3d0c997f7fab4bULL, 0x9ac35b96ad0ca168ULL},
            {0x949167dcf67cca52ULL, 0x5a36b2670f72c18eULL, 0xe6fcd8451dbe3801ULL, 0xf1ab30ea84e9617aULL},
        };
        const std::array<near_linear_table, 4> got[4] = {
            near_linear_thirdbands<70, 1, 3>(), near_linear_thirdbands<70, 3, 8>(),
            near_linear_thirdbands<70, 19, 48>(), near_linear_thirdbands<120, 5, 12>()};
        for (std::size_t p = 0; p < 4; ++p) {
            for (std::size_t d = 0; d < 4; ++d) {
                const std::uint64_t h = near_linear_fingerprint(got[p][d]);
                EXPECT_EQ(h, pins[p][d]) << "profile " << p << ", divisor " << (1U << d) << std::hex << " 0x" << h;
            }
        }
    }

    // @relation(CAT-IIR-TABLES-003, scope=function)
    TEST(iir_tables, NearLinearThirdBandsHoldTheirAttenuationAndDelay) {
        const char* const                      names[4] = {"super_economy", "economy", "balanced", "transparent"};
        const double                           attenuation_db[4] = {70.0, 70.0, 70.0, 120.0};
        const std::array<near_linear_table, 4> tables[4]         = {
            near_linear_thirdbands<70, 1, 3>(), near_linear_thirdbands<70, 3, 8>(),
            near_linear_thirdbands<70, 19, 48>(), near_linear_thirdbands<120, 5, 12>()};
        for (std::size_t p = 0; p < 4; ++p) {
            SCOPED_TRACE(names[p]);
            for (std::size_t d = 0; d < 4; ++d) {
                expect_near_linear_thirdband(tables[p][d], attenuation_db[p], 1U << d);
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
