/// @file test_biquad_design.cpp
/// @brief The recursive designs' contract (include/catenae/biquad_design.h).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/biquad_design.h"
#include "catenae/check.h"
#include "catenae_test/check_trap.h"
#include "stated_bound_support.h"

namespace {

    template <typename T>
    class biquad_design_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(biquad_design_formats, formats, );

    using catenae::biquad_response;
    using catenae::biquad_spec;
    using row_d = catenae::detail::biquad_row<double>;

    constexpr double k_pi = 3.141592653589793238462643383279502884;

    /// The cookbook's formula as it is printed (1 - cos w0, not the design's rewriting), a0
    /// divided out.
    row_d cookbook(const biquad_spec& s) {
        const double w0    = 2.0 * k_pi * s.frequency;
        const double cs    = std::cos(w0);
        const double alpha = std::sin(w0) / (2.0 * s.q);
        const double a     = std::pow(10.0, s.gain_db / 40.0);
        const double sa    = 2.0 * std::sqrt(a) * alpha;
        double       b0    = 0.0;
        double       b1    = 0.0;
        double       b2    = 0.0;
        double       a0    = 1.0 + alpha;
        double       a1    = -2.0 * cs;
        double       a2    = 1.0 - alpha;
        switch (s.response) {
        case biquad_response::lowpass:
            b0 = (1.0 - cs) / 2.0;
            b1 = 1.0 - cs;
            b2 = (1.0 - cs) / 2.0;
            break;
        case biquad_response::highpass:
            b0 = (1.0 + cs) / 2.0;
            b1 = -(1.0 + cs);
            b2 = (1.0 + cs) / 2.0;
            break;
        case biquad_response::bandpass_skirt:
            b0 = std::sin(w0) / 2.0;
            b1 = 0.0;
            b2 = -std::sin(w0) / 2.0;
            break;
        case biquad_response::bandpass_peak:
            b0 = alpha;
            b1 = 0.0;
            b2 = -alpha;
            break;
        case biquad_response::notch:
            b0 = 1.0;
            b1 = -2.0 * cs;
            b2 = 1.0;
            break;
        case biquad_response::allpass:
            b0 = 1.0 - alpha;
            b1 = -2.0 * cs;
            b2 = 1.0 + alpha;
            break;
        case biquad_response::peaking:
            b0 = 1.0 + alpha * a;
            b1 = -2.0 * cs;
            b2 = 1.0 - alpha * a;
            a0 = 1.0 + alpha / a;
            a2 = 1.0 - alpha / a;
            break;
        case biquad_response::low_shelf:
            b0 = a * ((a + 1.0) - (a - 1.0) * cs + sa);
            b1 = 2.0 * a * ((a - 1.0) - (a + 1.0) * cs);
            b2 = a * ((a + 1.0) - (a - 1.0) * cs - sa);
            a0 = (a + 1.0) + (a - 1.0) * cs + sa;
            a1 = -2.0 * ((a - 1.0) + (a + 1.0) * cs);
            a2 = (a + 1.0) + (a - 1.0) * cs - sa;
            break;
        case biquad_response::high_shelf:
            b0 = a * ((a + 1.0) + (a - 1.0) * cs + sa);
            b1 = -2.0 * a * ((a - 1.0) + (a + 1.0) * cs);
            b2 = a * ((a + 1.0) + (a - 1.0) * cs - sa);
            a0 = (a + 1.0) - (a - 1.0) * cs + sa;
            a1 = 2.0 * ((a - 1.0) - (a + 1.0) * cs);
            a2 = (a + 1.0) - (a - 1.0) * cs - sa;
            break;
        }
        return {b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0};
    }

    /// H(f) of rows held in any format, in double.
    template <typename C, std::size_t K>
    std::complex<double> response(const std::array<catenae::detail::biquad_row<C>, K>& rows, double f) {
        const std::complex<double> z1 = std::polar(1.0, -2.0 * k_pi * f);
        const std::complex<double> z2 = z1 * z1;
        std::complex<double>       h  = 1.0;
        for (const auto& c : rows) {
            h *= (static_cast<double>(c[0]) + static_cast<double>(c[1]) * z1 + static_cast<double>(c[2]) * z2)
                 / (1.0 + static_cast<double>(c[3]) * z1 + static_cast<double>(c[4]) * z2);
        }
        return h;
    }

    /// The group delay at f, by a central difference of the unwrapped phase.
    template <typename C, std::size_t K>
    double group_delay(const std::array<catenae::detail::biquad_row<C>, K>& rows, double f) {
        constexpr double h  = 1e-6;
        const double     lo = f - h < 0.0 ? 0.0 : f - h;
        const double     hi = f + h > 0.5 ? 0.5 : f + h;
        if (f <= 0.0 || f >= 0.5) {
            // At DC and Nyquist the phase is odd about f: twice the one-sided difference.
            const double at = f <= 0.0 ? 0.0 : 0.5;
            const double to = f <= 0.0 ? h : 0.5 - h;
            const double d  = std::arg(response(rows, to) / response(rows, at));
            return -d / (2.0 * k_pi * (to - at));
        }
        return -std::arg(response(rows, hi) / response(rows, lo)) / (2.0 * k_pi * (hi - lo));
    }

    constexpr std::array<biquad_response, 9> k_responses = {
        biquad_response::lowpass,       biquad_response::highpass,  biquad_response::bandpass_skirt,
        biquad_response::bandpass_peak, biquad_response::notch,     biquad_response::allpass,
        biquad_response::peaking,       biquad_response::low_shelf, biquad_response::high_shelf};

    /// The gain at f0 the cookbook gives each response.
    double gain_at_f0(const biquad_spec& s) {
        const double a = std::pow(10.0, s.gain_db / 40.0);
        switch (s.response) {
        case biquad_response::lowpass:
        case biquad_response::highpass:
        case biquad_response::bandpass_skirt:
            return s.q;
        case biquad_response::bandpass_peak:
        case biquad_response::allpass:
            return 1.0;
        case biquad_response::notch:
            return 0.0;
        case biquad_response::peaking:
            return a * a;
        case biquad_response::low_shelf:
        case biquad_response::high_shelf:
            return a; // a shelf: half its gain in dB
        }
        return 0.0;
    }

    /// The nominal latency's frequency: Nyquist for the high-pass, f0 for the band-passes, DC
    /// for the rest.
    double reference_frequency(const biquad_spec& spec) {
        if (spec.response == biquad_response::highpass) {
            return 0.5;
        }
        const bool band =
            spec.response == biquad_response::bandpass_skirt || spec.response == biquad_response::bandpass_peak;
        return band ? spec.frequency : 0.0;
    }

    /// One spec through from_spec() in S, against the formula as printed.
    template <typename S>
    void is_its_formula(const biquad_spec& spec) {
        const double tolerance = std::is_same<S, float>::value ? 1e-6 : 1e-12;
        const auto   made      = catenae::biquad_design<S>::from_spec(spec);
        ASSERT_TRUE(made.has_value()) << static_cast<int>(spec.response) << " at " << spec.frequency;
        const row_d want = cookbook(spec);
        const auto& got  = made->table()[0];
        for (std::size_t j = 0; j < 5; ++j) {
            // Within the formula's own rounding (its 1 - cos w0 at f0 = 0.01) and S's.
            ASSERT_NEAR(static_cast<double>(got[j]), want[j], tolerance * (1.0 + std::fabs(want[j])))
                << static_cast<int>(spec.response) << " coefficient " << j << " at " << spec.frequency << ", Q "
                << spec.q;
        }
        const double owed = gain_at_f0(spec);
        EXPECT_NEAR(std::abs(response(made->table(), spec.frequency)), owed, 1e4 * tolerance * (1.0 + owed))
            << static_cast<int>(spec.response) << " at " << spec.frequency << ", Q " << spec.q;
        if (spec.response == biquad_response::allpass) {
            for (const double f : {0.0, 0.05, 0.2, 0.45}) {
                EXPECT_NEAR(std::abs(response(made->table(), f)), 1.0, 1e3 * tolerance);
            }
        }
        // The nominal latency is the group delay, at the reference frequency, of the rows the design
        // holds, which at these f0 is the formula's within a thousandth.
        const std::array<row_d, 1> exact = {{want}};
        const double               gd    = group_delay(exact, reference_frequency(spec));
        EXPECT_NEAR(static_cast<double>(made->latency().nominal), gd, 1e-3 * (1.0 + std::fabs(gd)))
            << static_cast<int>(spec.response) << " at " << spec.frequency << ", Q " << spec.q;
        EXPECT_GE(made->latency().deviation, 0.0f);
    }

    // @relation(CAT-BIQUAD-DESIGN-001, scope=function)
    TYPED_TEST(biquad_design_formats, EachCookbookResponseIsItsFormula) {
#if defined(CATENAE_TEST_EMULATED)
        // Each from_spec() computes in software double there: one point of the grid below.
        const std::vector<double> frequencies = {0.1};
        const std::vector<double> qs          = {4.0};
        const std::vector<double> gains       = {9.0};
#else
        const std::vector<double> frequencies = {0.01, 0.1, 0.3};
        const std::vector<double> qs          = {0.5, 0.7071, 4.0};
        const std::vector<double> gains       = {-6.0, 9.0};
#endif
        for (const biquad_response r : k_responses) {
            for (const double f0 : frequencies) {
                for (const double q : qs) {
                    for (const double g : gains) {
                        is_its_formula<TypeParam>({r, f0, q, g});
                    }
                }
            }
        }
    }

    /// The largest |group delay - nominal| over 4,097 points from 0 to 1/2, where the power gain is
    /// at least half less a 64th of its largest there (3.08 dB), or everywhere.
    double deviation_by_scan(const std::array<row_d, 1>& rows, double nominal, bool everywhere) {
        constexpr int points = 4096;
        double        peak   = 0.0;
        for (int i = 0; i <= points; ++i) {
            const double m = std::abs(response(rows, 0.5 * i / points));
            peak           = m > peak ? m : peak;
        }
        double dev = 0.0;
        for (int i = 0; i <= points; ++i) {
            const double f = 0.5 * i / points;
            if (everywhere || std::abs(response(rows, f)) >= peak * std::sqrt(0.4921875)) {
                const double d = std::fabs(group_delay(rows, f) - nominal);
                dev            = d > dev ? d : dev;
            }
        }
        return dev;
    }

    // @relation(CAT-BIQUAD-DESIGN-001, scope=function)
    TEST(biquad_design, TheDeviationIsReadOverThePassband) {
        // A low-pass's is over the band within 3.08 dB of its largest gain: at Q = 1/sqrt(2) the
        // band ends just past f0, and its group delay peaks inside it, near 0.07.
        const auto lp =
            catenae::biquad_design<double>::from_spec({biquad_response::lowpass, 0.1, 0.70710678118654752, 0.0});
        ASSERT_TRUE(lp.has_value());
        const double lp_dev = deviation_by_scan(lp->table(), group_delay(lp->table(), 0.0), false);
        EXPECT_NEAR(static_cast<double>(lp->latency().deviation), lp_dev, 0.01 * lp_dev);
        EXPECT_GT(group_delay(lp->table(), 0.07), group_delay(lp->table(), 0.1)); // the peak is inside the band
        // A band-pass's is around f0, where its nominal is read.
        const auto bp = catenae::biquad_design<double>::from_spec({biquad_response::bandpass_peak, 0.2, 3.0, 0.0});
        ASSERT_TRUE(bp.has_value());
        const double bp_dev = deviation_by_scan(bp->table(), group_delay(bp->table(), 0.2), false);
        EXPECT_NEAR(static_cast<double>(bp->latency().deviation), bp_dev, 0.01 * bp_dev);
        // An all-pass's is over every frequency: its group delay peaks near f0.
        const auto ap = catenae::biquad_design<double>::from_spec({biquad_response::allpass, 0.2, 2.0, 0.0});
        ASSERT_TRUE(ap.has_value());
        const double ap_dev = deviation_by_scan(ap->table(), group_delay(ap->table(), 0.0), true);
        EXPECT_NEAR(static_cast<double>(ap->latency().deviation), ap_dev, 0.01 * ap_dev);
        // A peaking EQ of 0 dB delays nothing.
        const auto flat = catenae::biquad_design<double>::from_spec({biquad_response::peaking, 0.2, 2.0, 0.0});
        ASSERT_TRUE(flat.has_value());
        EXPECT_NEAR(static_cast<double>(flat->latency().nominal), 0.0, 1e-12);
        EXPECT_NEAR(static_cast<double>(flat->latency().deviation), 0.0, 1e-12);
    }

    template <typename S, std::size_t Order>
    void butterworth_is_its_definition(double fc) {
        const auto made = catenae::butterworth_design<S, Order>::from_spec(catenae::butterworth_spec{fc});
        ASSERT_TRUE(made.has_value()) << Order << " at " << fc;
        const auto& rows = made->table();
        // The coefficients rounded to float move the response most at a low cutoff: measured at
        // the battery's, 7.5e-7 at the cutoff and 2.3e-5 at DC (order 8 at 0.01), so twice that.
        const bool   is_float = std::is_same<S, float>::value;
        const double at_cut   = is_float ? 1.5e-6 : 1e-9;
        const double at_dc    = is_float ? 5e-5 : 1e-9;
        EXPECT_NEAR(std::abs(response(rows, fc)), 1.0 / std::sqrt(2.0), at_cut) << Order << " at " << fc;
        EXPECT_NEAR(std::abs(response(rows, 0.0)), 1.0, at_dc) << Order << " at " << fc;
        EXPECT_EQ(std::abs(response(rows, 0.5)), 0.0) << Order << " at " << fc; // b0 - b1 + b2 is 0 exactly
        const double tol = is_float ? 1e-6 : 1e-12;
        // Each section is the cookbook low-pass at a Butterworth Q, the lowest Q first, so the
        // poles' radius, sqrt(a2), increases.
        double last_radius = 0.0;
        for (std::size_t i = 0; i < Order / 2; ++i) {
            const std::size_t k = Order / 2 - 1 - i;
            const double      q = 1.0 / (2.0 * std::sin(static_cast<double>(2 * k + 1) * k_pi / (2.0 * Order)));
            const row_d       c = cookbook({biquad_response::lowpass, fc, q, 0.0});
            for (std::size_t j = 0; j < 5; ++j) {
                EXPECT_NEAR(static_cast<double>(rows[i][j]), c[j], tol * (1.0 + std::fabs(c[j])))
                    << Order << " section " << i << " coefficient " << j;
            }
            const double radius = std::sqrt(static_cast<double>(rows[i][4]));
            EXPECT_GT(radius, last_radius) << Order << " section " << i;
            last_radius = radius;
        }
    }

    // @relation(CAT-BIQUAD-DESIGN-002, scope=function)
    TYPED_TEST(biquad_design_formats, AButterworthIsMinusThreeDecibelsAtItsCutoff) {
        for (const double fc : {0.01, 0.1, 0.25, 0.45}) {
            butterworth_is_its_definition<TypeParam, 2>(fc);
            butterworth_is_its_definition<TypeParam, 4>(fc);
            butterworth_is_its_definition<TypeParam, 8>(fc);
            butterworth_is_its_definition<TypeParam, 16>(fc);
        }
        // DspTap's latency numbers at order 4: 2.51 frames of deviation on a nominal of 4.02 at
        // 0.1, 2.39 on 1.31 at 0.25.
        const auto at_tenth = catenae::butterworth_design<TypeParam, 4>::from_spec(catenae::butterworth_spec{0.1});
        const auto at_fifth = catenae::butterworth_design<TypeParam, 4>::from_spec(catenae::butterworth_spec{0.25});
        ASSERT_TRUE(at_tenth.has_value() && at_fifth.has_value());
        EXPECT_NEAR(at_tenth->latency().nominal, 4.02f, 0.005f);
        EXPECT_NEAR(at_tenth->latency().deviation, 2.51f, 0.005f);
        EXPECT_NEAR(at_fifth->latency().nominal, 1.31f, 0.005f);
        EXPECT_NEAR(at_fifth->latency().deviation, 2.39f, 0.005f);
    }

    template <typename E>
    catenae::status error_of(const E& e) {
        return e.has_value() ? catenae::status{} : e.error();
    }

    template <typename S, std::size_t Order>
    void butterworth_bounds() {
        using b             = catenae::butterworth_design<S, Order>;
        const double lowest = catenae::min_frequency<S>;
        EXPECT_TRUE(b::from_spec(catenae::butterworth_spec{lowest}).has_value()) << Order;
        EXPECT_TRUE(b::from_spec(catenae::butterworth_spec{0.5 - lowest}).has_value()) << Order;
        EXPECT_EQ(error_of(b::from_spec(catenae::butterworth_spec{lowest * 0.99})), catenae::status::out_of_range)
            << Order;
        EXPECT_EQ(error_of(b::from_spec(catenae::butterworth_spec{0.5 - lowest * 0.99})), catenae::status::out_of_range)
            << Order;
        EXPECT_EQ(error_of(b::from_spec(catenae::butterworth_spec{0.0})), catenae::status::out_of_range) << Order;
        EXPECT_EQ(error_of(b::from_spec(catenae::butterworth_spec{std::numeric_limits<double>::quiet_NaN()})),
                  catenae::status::invalid_argument);
        EXPECT_EQ(error_of(b::from_spec(catenae::butterworth_spec{std::numeric_limits<double>::infinity()})),
                  catenae::status::invalid_argument);
    }

    // @relation(CAT-BIQUAD-DESIGN-003, scope=function)
    TYPED_TEST(biquad_design_formats, MakeRejectsWhatItsCardNames) {
        using d                 = catenae::biquad_design<TypeParam>;
        constexpr double nan    = std::numeric_limits<double>::quiet_NaN();
        constexpr double inf    = std::numeric_limits<double>::infinity();
        const double     lowest = catenae::min_frequency<TypeParam>;
        EXPECT_EQ(error_of(d::from_spec({biquad_response::lowpass, nan, 0.7, 0.0})), catenae::status::invalid_argument);
        EXPECT_EQ(error_of(d::from_spec({biquad_response::lowpass, inf, 0.7, 0.0})), catenae::status::invalid_argument);
        EXPECT_EQ(error_of(d::from_spec({biquad_response::lowpass, 0.1, 0.0, 0.0})), catenae::status::invalid_argument);
        EXPECT_EQ(error_of(d::from_spec({biquad_response::lowpass, 0.1, -1.0, 0.0})),
                  catenae::status::invalid_argument);
        EXPECT_EQ(error_of(d::from_spec({biquad_response::lowpass, 0.1, nan, 0.0})), catenae::status::invalid_argument);
        EXPECT_EQ(error_of(d::from_spec({biquad_response::peaking, 0.1, 0.7, nan})), catenae::status::invalid_argument);
        EXPECT_EQ(error_of(d::from_spec({static_cast<biquad_response>(99), 0.1, 0.7, 0.0})),
                  catenae::status::invalid_argument);
        EXPECT_TRUE(d::from_spec({biquad_response::lowpass, 0.1, 0.7, nan}).has_value()); // a low-pass reads no gain
        EXPECT_EQ(error_of(d::from_spec({biquad_response::lowpass, lowest * 0.99, 0.7, 0.0})),
                  catenae::status::out_of_range);
        EXPECT_EQ(error_of(d::from_spec({biquad_response::lowpass, 0.5, 0.7, 0.0})), catenae::status::out_of_range);
        EXPECT_EQ(error_of(d::from_spec({biquad_response::lowpass, -0.1, 0.7, 0.0})), catenae::status::out_of_range);
        // Coefficients that overflow TypeParam.
        EXPECT_EQ(error_of(d::from_spec({biquad_response::peaking, 0.1, 0.7, 4000.0})), catenae::status::out_of_range);
        for (const biquad_response r : k_responses) {
            EXPECT_TRUE(d::from_spec({r, lowest, 0.7, 6.0}).has_value()) << static_cast<int>(r);
            EXPECT_TRUE(d::from_spec({r, 0.5 - lowest, 0.7, 6.0}).has_value()) << static_cast<int>(r);
        }
        butterworth_bounds<TypeParam, 2>();
        butterworth_bounds<TypeParam, 4>();
        butterworth_bounds<TypeParam, 8>();
        butterworth_bounds<TypeParam, 16>();
    }

    /// The transition matrix of the rows as S runs them, from the kernel itself: column j is
    /// one zero-input frame from the state e_j. Independent of the design's algebra.
    template <typename S, std::size_t K>
    std::vector<double> kernel_transition(const std::array<catenae::detail::biquad_row<S>, K>& rows) {
        constexpr std::size_t D = 2 * K;
        std::vector<double>   a(D * D);
        std::array<row_d, K>  exact{};
        for (std::size_t k = 0; k < K; ++k) {
            for (std::size_t j = 0; j < 5; ++j) {
                exact[k][j] = static_cast<double>(rows[k][j]);
            }
        }
        for (std::size_t j = 0; j < D; ++j) {
            std::array<double, D> z{};
            z[j] = 1.0;
            // The kernel's state order is z1[K] then z2[K]; the matrix's is (z1, z2) per section.
            std::array<double, D> kz{};
            for (std::size_t k = 0; k < K; ++k) {
                kz[k]     = z[2 * k];
                kz[K + k] = z[2 * k + 1];
            }
            static_cast<void>(catenae::detail::biquad_cascade_frame<double, K>(exact, kz.data(), 0.0));
            for (std::size_t k = 0; k < K; ++k) {
                a[(2 * k) * D + j]     = kz[k];
                a[(2 * k + 1) * D + j] = kz[K + k];
            }
        }
        return a;
    }

    /// The first n with start + ln ||A^n||_inf < goal, and one past the last n without, up to a
    /// horizon: multiplying A in, one frame at a time.
    struct crossings {
        std::size_t first;
        std::size_t after_last;
    };

    /// p a, both D x D.
    template <std::size_t D>
    std::vector<double> product(const std::vector<double>& p, const std::vector<double>& a) {
        std::vector<double> r(D * D, 0.0);
        for (std::size_t i = 0; i < D; ++i) {
            for (std::size_t k = 0; k < D; ++k) {
                for (std::size_t j = 0; j < D; ++j) {
                    r[i * D + j] += p[i * D + k] * a[k * D + j];
                }
            }
        }
        return r;
    }

    /// The largest row sum of magnitudes.
    template <std::size_t D>
    double inf_norm(const std::vector<double>& m) {
        double norm = 0.0;
        for (std::size_t i = 0; i < D; ++i) {
            double r = 0.0;
            for (std::size_t j = 0; j < D; ++j) {
                r += std::fabs(m[i * D + j]);
            }
            norm = r > norm ? r : norm;
        }
        return norm;
    }

    template <std::size_t D>
    crossings frames_until(const std::vector<double>& a, double start, double goal, std::size_t horizon) {
        std::vector<double> p(D * D, 0.0);
        for (std::size_t i = 0; i < D; ++i) {
            p[i * D + i] = 1.0;
        }
        double    scale = 0.0;
        crossings c{0, 1};
        for (std::size_t n = 1; n <= horizon; ++n) {
            p                 = product<D>(p, a);
            const double norm = inf_norm<D>(p);
            for (double& v : p) {
                v /= norm;
            }
            scale += std::log(norm);
            if (start + scale < goal) {
                c.first = c.first == 0 ? n : c.first;
            }
            else {
                c.after_last = n + 1;
            }
        }
        return c;
    }

    template <typename S, std::size_t K>
    void tails_are_their_decay(const catenae::biquad_design<S, K>& d, const char* what) {
        const std::vector<double> a = kernel_transition<S, K>(d.table());
        // ||A^n|| is not monotone: it rises and falls within a period of the slowest pole, so
        // the bound can be met at one frame and missed at a later one. The search lands between
        // the first frame it is met and the last it is missed (the card's honest limit).
        const double      top       = std::log(static_cast<double>(std::numeric_limits<S>::max()));
        const double      bottom    = std::log(static_cast<double>(std::numeric_limits<S>::min()));
        const std::size_t horizon   = 2 * d.tail_frames() + 64;
        const crossings   exact     = frames_until<2 * K>(a, top, bottom, horizon);
        const crossings   practical = frames_until<2 * K>(a, 0.0, std::log(1e-6), horizon);
        EXPECT_GE(d.tail_frames(), exact.first + K) << what;
        EXPECT_LE(d.tail_frames(), exact.after_last + K) << what;
        EXPECT_GE(d.practical_tail_frames(), practical.first + K) << what;
        EXPECT_LE(d.practical_tail_frames(), practical.after_last + K) << what;
        EXPECT_GT(d.tail_frames(), d.practical_tail_frames()) << what;
        // The residue: 256 smallest normal values at least in float, and in double, whose own is
        // below a float's range, float's smallest positive value.
        if (std::is_same<S, float>::value) {
            EXPECT_GE(d.flush_residue(), 256.0f * std::numeric_limits<float>::min()) << what;
        }
        else {
            EXPECT_EQ(d.flush_residue(), std::numeric_limits<float>::denorm_min()) << what;
        }
    }

    // @relation(CAT-BIQUAD-DESIGN-004, scope=function)
    TYPED_TEST(biquad_design_formats, TheTailsAreTheDecayTheyState) {
        tails_are_their_decay(*catenae::butterworth_design<TypeParam, 2>::from_spec(catenae::butterworth_spec{0.1}),
                              "order 2 at 0.1");
        tails_are_their_decay(*catenae::biquad_design<TypeParam>::from_spec({biquad_response::allpass, 0.3, 0.7, 0.0}),
                              "all-pass");
#if !defined(CATENAE_TEST_EMULATED)
        // Under an emulator these take minutes of software double: the hosted legs run them.
        tails_are_their_decay(*catenae::butterworth_design<TypeParam, 4>::from_spec(catenae::butterworth_spec{0.05}),
                              "order 4 at 0.05");
        tails_are_their_decay(*catenae::butterworth_design<TypeParam, 8>::from_spec(catenae::butterworth_spec{0.2}),
                              "order 8 at 0.2");
        tails_are_their_decay(*catenae::biquad_design<TypeParam>::from_spec({biquad_response::peaking, 0.05, 3.0, 9.0}),
                              "peaking");
        tails_are_their_decay(*catenae::biquad_design<TypeParam>::from_spec({biquad_response::notch, 0.15, 8.0, 0.0}),
                              "notch");
#endif
    }

    // @relation(CAT-BIQUAD-DESIGN-004, scope=function)
    TEST(biquad_design, TheTailsArePlansFigures) {
        // PLAN.md 4: an order-8 Butterworth's exact tail is 14,736 frames at 0.01 of the rate and
        // 149,085 at 0.001 (DspTap's float window, carried bit for bit).
        EXPECT_EQ((catenae::butterworth_design<float, 8>::from_spec(catenae::butterworth_spec{0.01})->tail_frames()),
                  14736u);
        EXPECT_EQ((catenae::butterworth_design<float, 8>::from_spec(catenae::butterworth_spec{0.001})->tail_frames()),
                  149085u);
    }

#if !defined(CATENAE_TEST_EMULATED)
    // Under an emulator this takes minutes of software double: the hosted legs run it. The search
    // is binary, over the transition's powers of two, and ||A^n|| rises and falls within the
    // slowest pole's period: an order-8 float Butterworth at 0.01 meets its bound first at its
    // tail, misses it again later, and holds it for good only 18 frames on.
    // @relation(CAT-BIQUAD-DESIGN-012, scope=function)
    TEST(biquad_design, ATailCanFallShortOfTheLastFrameItsBoundFails) {
        const auto d = catenae::butterworth_design<float, 8>::from_spec(catenae::butterworth_spec{0.01});
        ASSERT_TRUE(d.has_value());
        const std::vector<double> a      = kernel_transition<float, 4>(d->table());
        const double              top    = std::log(static_cast<double>(std::numeric_limits<float>::max()));
        const double              bottom = std::log(static_cast<double>(std::numeric_limits<float>::min()));
        const crossings           exact  = frames_until<8>(a, top, bottom, 2 * d->tail_frames() + 64);
        EXPECT_EQ(d->tail_frames(), exact.first + 4);
        EXPECT_EQ(exact.after_last + 4 - d->tail_frames(), 18u);
    }
#endif

    // @relation(CAT-BIQUAD-DESIGN-005, scope=function)
    TYPED_TEST(biquad_design_formats, FromTableAcceptsAStableTableBitForBit) {
        using d2             = catenae::biquad_design<TypeParam, 2>;
        using table          = typename d2::table_type;
        constexpr table rows = {{{TypeParam(0.25), TypeParam(0.5), TypeParam(0.25), TypeParam(-0.5), TypeParam(0.25)},
                                 {TypeParam(1), TypeParam(-1), TypeParam(0.5), TypeParam(0.1), TypeParam(0.9)}}};
        constexpr catenae::biquad_numbers numbers = {2.5f, 1.0f, 900, 120, 3e-36f};
        constexpr d2                      made = d2::from_table(rows, numbers); // a constant: checked at compile time
        static_assert(made.latency().nominal > 2.0f, "the table's numbers, as given");
        EXPECT_EQ(std::memcmp(made.table().data(), rows.data(), sizeof(table)), 0);
        EXPECT_EQ(made.tail_frames(), 900u);
        EXPECT_EQ(made.practical_tail_frames(), 120u);
        EXPECT_EQ(made.flush_residue(), 3e-36f);
    }

    // @relation(CAT-BIQUAD-DESIGN-005, scope=function)
    TYPED_TEST(biquad_design_formats, FromTableRefusesAPoleOnOrOutsideTheCircle) {
        using d1            = catenae::biquad_design<TypeParam, 1>;
        using table         = typename d1::table_type;
        const auto      n   = catenae::biquad_numbers{0.0f, 0.0f, 1, 1, 0.0f};
        const TypeParam nan = std::numeric_limits<TypeParam>::quiet_NaN();
        const TypeParam inf = std::numeric_limits<TypeParam>::infinity();
        for (const table t :
             {table{{{TypeParam(1), TypeParam(0), TypeParam(0), TypeParam(0), TypeParam(1)}}},      // |a2| = 1
              table{{{TypeParam(1), TypeParam(0), TypeParam(0), TypeParam(0), TypeParam(-1)}}},     // a2 = -1
              table{{{TypeParam(1), TypeParam(0), TypeParam(0), TypeParam(1.5), TypeParam(0.5)}}},  // a1 = 1 + a2
              table{{{TypeParam(1), TypeParam(0), TypeParam(0), TypeParam(-1.5), TypeParam(0.5)}}}, // -a1 = 1 + a2
              table{
                  {{TypeParam(1), TypeParam(0), TypeParam(0), TypeParam(2.5), TypeParam(0.9)}}}, // outside the triangle
              table{{{nan, TypeParam(0), TypeParam(0), TypeParam(0), TypeParam(0.5)}}},          // a NaN
              table{{{TypeParam(1), TypeParam(0), TypeParam(0), nan, TypeParam(0.5)}}},    // a NaN in the denominator
              table{{{inf, TypeParam(0), TypeParam(0), TypeParam(0), TypeParam(0.5)}}}}) { // an infinity
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(d1::from_table(t, n)));
        }
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(d1::from_table(
                                 table{{{TypeParam(1), TypeParam(0), TypeParam(0), TypeParam(0), TypeParam(0.5)}}},
                                 {std::numeric_limits<float>::quiet_NaN(), 0.0f, 1, 1, 0.0f})));
        // Judged exactly: a2 a hair inside, and a1 just below 1 + a2 where the sum rounds to 1.
        const TypeParam tiny   = std::numeric_limits<TypeParam>::min();
        const d1        inside = d1::from_table(table{{{TypeParam(1), TypeParam(0), TypeParam(0), TypeParam(0),
                                                        std::nextafter(TypeParam(1), TypeParam(0))}}},
                                                n);
        EXPECT_LT(inside.table()[0][4], TypeParam(1));
        const d1 edge = d1::from_table(table{{{TypeParam(1), TypeParam(0), TypeParam(0), TypeParam(1), tiny}}},
                                       n); // 1 < 1 + tiny, exactly
        EXPECT_EQ(edge.table()[0][3], TypeParam(1));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(d1::from_table(
                                 table{{{TypeParam(1), TypeParam(0), TypeParam(0), TypeParam(1), -tiny}}}, n)));
    }

    /// The deviation a design states whose table states this one: a stable section in float, and one
    /// in q31 at a gain shift of 1.
    float table_states(float deviation) noexcept {
        using design = catenae::biquad_design<float, 1>;
        return design::from_table(design::table_type{{{0.25f, 0.5f, 0.25f, -0.5f, 0.25f}}},
                                  {2.5f, deviation, 900, 120, 3e-36f})
            .latency()
            .deviation;
    }

    float fixed_table_states(float deviation) noexcept {
        using design = catenae::biquad_design<catenae::q31, 1>;
        return design::from_table(design::table_type{{{268435456, 536870912, 268435456, -536870912, 268435456}}},
                                  {2.5f, deviation, 900, 120, 0.0f}, 1)
            .latency()
            .deviation;
    }

    // A deviation that is not finite or is below 0 is refused, and one that is neither is stated, as given
    // above 0 and as 0 at -0, with the thread's flush-to-zero bits set and clear.
    // @relation(CAT-BIQUAD-DESIGN-005, scope=function)
    TEST(biquad_table_deviation, IsCheckedAlikeWhateverTheFlushToZero) {
        stated_bound_support::expect_checked_alike(&table_states);
        stated_bound_support::expect_checked_alike(&fixed_table_states);
        // In a constant the same: -0 is stated as 0, and a subnormal above 0 as given.
        using design                         = catenae::biquad_design<float, 1>;
        constexpr float              k_tiny  = std::numeric_limits<float>::denorm_min();
        constexpr design::table_type k_rows  = {{{0.25f, 0.5f, 0.25f, -0.5f, 0.25f}}};
        constexpr design             k_below = design::from_table(k_rows, {2.5f, -0.0f, 900, 120, 3e-36f});
        constexpr design             k_above = design::from_table(k_rows, {2.5f, k_tiny, 900, 120, 3e-36f});
        EXPECT_EQ(stated_bound_support::bits_of(k_below.latency().deviation), stated_bound_support::k_zero);
        EXPECT_EQ(stated_bound_support::bits_of(k_above.latency().deviation), stated_bound_support::k_least);
    }

    // A subnormal deviation is read by its bits: one below 0 is refused and one above 0 is stated as
    // given, whether or not the thread that makes the design flushes subnormals to zero.
    // @relation(CAT-BIQUAD-DESIGN-013, scope=function)
    TEST(biquad_table_deviation, ASubnormalOneIsReadByItsBits) {
        stated_bound_support::expect_a_subnormal_is_read_by_its_bits(&table_states);
        stated_bound_support::expect_a_subnormal_is_read_by_its_bits(&fixed_table_states);
    }

    /// A stage's output from a step of `level` held 40 / f frames, in dB against the level.
    template <typename Stage>
    double settled_db(const Stage& stage, double f, double level) {
        using value = typename Stage::input_port::value_type;
        typename Stage::state st{};
        catenae::no_workspace ws;
        const auto            frames = static_cast<std::size_t>(40.0 / f);
        const value           x      = static_cast<value>(level);
        value                 y      = 0;
        for (std::size_t i = 0; i < frames; ++i) {
            static_cast<void>(stage.run(st, ws, catenae::span<const value>(&x, 1), catenae::span<value>(&y, 1)));
        }
        return 20.0 * std::log10(std::fabs(static_cast<double>(y)) / level);
    }

    /// The farthest the settled gain of S's Butterworth low-passes of order 2 and 8 and of its
    /// +6 dB low shelf at `f` is from the design's, over steps of 0, -40 and -80 dBFS, in dB.
    template <typename S>
    double worst_settled_error_db(double f) {
        const auto low2  = catenae::butterworth_design<S, 2>::from_spec(catenae::butterworth_spec{f});
        const auto low8  = catenae::butterworth_design<S, 8>::from_spec(catenae::butterworth_spec{f});
        const auto shelf = catenae::biquad_design<S>::from_spec({biquad_response::low_shelf, f, 0.7071, 6.0});
        EXPECT_TRUE(low2.has_value() && low8.has_value() && shelf.has_value()) << f;
        if (!(low2.has_value() && low8.has_value() && shelf.has_value())) {
            // A design another libm's rounding refused is the one failed expectation above, and no
            // bound holds it: reading it would be a failed check, which stops the battery.
            return std::numeric_limits<double>::infinity();
        }
        double worst = 0.0;
        for (const double level : {1.0, 1e-2, 1e-4}) {
            worst = std::max(worst, std::fabs(settled_db(catenae::butterworth<S, 1, 2>(*low2), f, level)));
            worst = std::max(worst, std::fabs(settled_db(catenae::butterworth<S, 1, 8>(*low8), f, level)));
            worst = std::max(worst, std::fabs(settled_db(catenae::biquad<S, 1, 1>(*shelf), f, level) - 6.0));
        }
        return worst;
    }

    // The audit of 2026-12-01, finding 3: single precision in a direct form. from_spec() gives a float
    // design down to 1e-4 of the rate, stable, whose gain at and below its frequency is the double
    // design's only from about 1e-3 up, and below that is off by decibels that depend on the
    // signal's level. `min_frequency`'s comment states each band's worst and this pins it; it prints what it
    // measures.
    // @relation(CAT-BIQUAD-DESIGN-011, scope=function)
    TEST(biquad_design, AFloatDesignsLowFrequencyGainIsAsStated) {
        struct band {
            double from;
            double to;
            double bound_db;
        };
        // Measured on the hosted Linux leg (GCC 13, glibc): 4.28, 0.90, 0.19, 0.077, 0.026 and
        // 0.002 dB. Another libm rounds a design's rows otherwise, so each bound has room.
        const std::vector<band> bands = {{1e-4, 2e-4, 6.0}, {2e-4, 5e-4, 2.0},  {5e-4, 1e-3, 0.3},
                                         {1e-3, 2e-3, 0.1}, {2e-3, 5e-3, 0.05}, {5e-3, 1e-2, 0.005}};
#if defined(CATENAE_TEST_EMULATED)
        const std::size_t first  = 3; // from 1e-3: a step at 1e-4 is 400,000 frames a design
        const int         points = 2;
#else
        const std::size_t first  = 0;
        const int         points = 12;
#endif
        for (std::size_t b = first; b < bands.size(); ++b) {
            double worst = 0.0;
            for (int i = 0; i < points; ++i) {
                const double f = bands[b].from * std::pow(bands[b].to / bands[b].from, static_cast<double>(i) / points);
                worst          = std::max(worst, worst_settled_error_db<float>(f));
            }
            if (b == 0) {
                // 20 Hz at 192 kHz, the audit's case: -4.3 dB from a step of -80 dBFS.
                worst = std::max(worst, worst_settled_error_db<float>(20.0 / 192000.0));
                EXPECT_GT(worst, 1.0) << "the limit the card states; a kernel that holds it changes both";
            }
            std::printf("float, %.4f to %.4f of the rate: settled gain within %.3f dB\n", bands[b].from, bands[b].to,
                        worst);
            EXPECT_LE(worst, bands[b].bound_db) << bands[b].from;
        }
        // The double design holds where float does not.
        EXPECT_LT(worst_settled_error_db<double>(bands[first].from), 1e-6);
    }

#if !defined(CATENAE_TEST_EMULATED) // a million frames a design
    /// What a stage does to a tone, or a design says it does.
    struct at_a_tone {
        double db;    // its gain
        double delay; // its group delay, in frames
    };

    /// A stage's own gain and group delay at `f`, from its output for an impulse of `level` and
    /// 2^20 - 1 zeros: the transform of the output at f, and its derivative.
    template <typename Stage>
    at_a_tone measured_at(const Stage& stage, double f, double level) {
        using value = typename Stage::input_port::value_type;
        typename Stage::state st{};
        catenae::no_workspace ws{};
        std::vector<value>    in(4096, value(0));
        std::vector<value>    out(in.size());
        in[0]                       = static_cast<value>(level);
        std::complex<double> sum    = 0.0;
        std::complex<double> ramped = 0.0;
        for (std::size_t n = 0; n < (std::size_t{1} << 20U); n += in.size()) {
            static_cast<void>(stage.run(st, ws, catenae::span<const value>(in), catenae::span<value>(out)));
            in[0] = value(0);
            for (std::size_t i = 0; i < out.size(); ++i) {
                const auto                 at = static_cast<double>(n + i);
                const std::complex<double> y =
                    static_cast<double>(out[i]) * std::polar(1.0, -2.0 * k_pi * std::fmod(f * at, 1.0));
                sum += y;
                ramped += at * y;
            }
        }
        return {20.0 * std::log10(std::abs(sum) / level), (ramped / sum).real()};
    }

    // What the limit is at its worst: a float peaking section of +12 dB and Q 10 at 20 Hz of
    // 192 kHz. Its rows, rounded to float, are another filter's than the one asked for, and the
    // stage's output is neither's and changes with its level, since its recursion rounds too. The
    // design is made all the same, and states the delay of its rows.
    // @relation(CAT-BIQUAD-DESIGN-011, scope=function)
    TEST(biquad_design, AFloatResonanceAtALowFrequencyIsNotTheOneAskedFor) {
        const double      f = 20.0 / 192000.0;
        const biquad_spec spec{biquad_response::peaking, f, 10.0, 12.0};
        const auto        in_float  = catenae::biquad_design<float>::from_spec(spec);
        const auto        in_double = catenae::biquad_design<double>::from_spec(spec);
        ASSERT_TRUE(in_float.has_value() && in_double.has_value());
        const double    held  = 20.0 * std::log10(std::abs(response(in_float->table(), f)));
        const at_a_tone loud  = measured_at(catenae::biquad<float, 1, 1>(*in_float), f, 1.0);
        const at_a_tone quiet = measured_at(catenae::biquad<float, 1, 1>(*in_float), f, 1e-3);
        const at_a_tone want  = measured_at(catenae::biquad<double, 1, 1>(*in_double), f, 1.0);
        std::printf("float peaking, +12 dB and Q 10 at 20 Hz of 192 kHz: its rows give %.3f dB there, its output "
                    "%.3f dB from an impulse of 1 and %.3f dB from one of 1e-3; the double stage's %.3f dB\n",
                    held, loud.db, quiet.db, want.db);
        std::printf("its group delay there, in frames: %.1f and %.1f from the output, the double stage's %.1f; the "
                    "design states %.2f at DC, the double design %.1f\n",
                    loud.delay, quiet.delay, want.delay, static_cast<double>(in_float->latency().nominal),
                    static_cast<double>(in_double->latency().nominal));
        // The requirement's figures, each to its last digit.
        EXPECT_NEAR(held, 4.22, 0.005);
        EXPECT_NEAR(loud.db, 9.56, 0.005);
        EXPECT_NEAR(quiet.db, 5.42, 0.005);
        EXPECT_NEAR(want.db, 12.0, 1e-3);
        EXPECT_NEAR(static_cast<double>(in_float->latency().nominal), -244.25, 0.005);
        EXPECT_NEAR(static_cast<double>(in_double->latency().nominal), -228.3, 0.05);
    }
#endif

    // @relation(CAT-BIQUAD-DESIGN-006, scope=function)
    TEST(biquad_design, InQ31TheTableIsQ2Point30) {
        using d1                   = catenae::biquad_design<catenae::q31, 1>;
        using table                = d1::table_type;
        constexpr std::int32_t one = std::int32_t{1} << 30;
        static_assert(std::is_same<d1::coefficient_type, std::int32_t>::value, "Q2.30 in an int32");
        constexpr d1 half = d1::from_table(table{{{one / 4, one / 2, one / 4, -one / 2, one / 4}}},
                                           catenae::biquad_numbers{1.0f, 0.5f, 10, 5, 0.0f});
        EXPECT_EQ(half.table()[0][1], one / 2);
        const auto n = catenae::biquad_numbers{0.0f, 0.0f, 1, 1, 0.0f};
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(d1::from_table(table{{{one, 0, 0, 0, one}}}, n)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(d1::from_table(table{{{one, 0, 0, one + one / 2, one / 2}}}, n)));
        EXPECT_EQ(d1::from_table(table{{{one, 0, 0, one, 1}}}, n).table()[0][4], 1); // 2^30 < 2^30 + 1
    }

} // namespace
