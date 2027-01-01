/// @file test_response_kernel.cpp
/// @brief The response kernel (include/catenae/detail/response_kernel.h) against the closed forms.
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

#include <gtest/gtest.h>

#include "catenae/biquad_design.h"
#include "catenae/detail/response_kernel.h"
#include "catenae/svf_design.h"

namespace {

    using catenae::biquad_response;
    using catenae::biquad_spec;
    using catenae::span;
    using catenae::svf_response;
    using catenae::detail::biquad_row;
    using catenae::detail::response_point;
    using catenae::detail::response_point_of;
    using catenae::detail::response_terms;
    using catenae::detail::response_terms_of;
    using catenae::detail::s_section;
    using catenae::detail::section_delay;
    using catenae::detail::section_of;
    using catenae::detail::section_of_svf;
    using catenae::detail::section_power;
    using catenae::detail::section_read;
    using catenae::detail::sections_delay;

    using wide = long double;

    constexpr wide k_pi = 3.141592653589793238462643383279502884L;

    std::uint32_t bits_of(float x) {
        std::uint32_t out = 0;
        std::memcpy(&out, &x, sizeof out);
        return out;
    }

    std::uint64_t bits_of(double x) {
        std::uint64_t out = 0;
        std::memcpy(&out, &x, sizeof out);
        return out;
    }

    /// What a row b0, b1, b2, a1, a2 is at f, by its transfer function in z: its power gain, and
    /// its group delay as the real part of each polynomial's derivative over itself.
    struct direct {
        wide power;
        wide delay;
    };

    direct direct_of(const std::array<wide, 5>& c, wide f) {
        const std::complex<wide> zi  = std::polar(wide{1}, -2 * k_pi * f);
        const std::complex<wide> zi2 = zi * zi;
        const std::complex<wide> b   = c[0] + c[1] * zi + c[2] * zi2;
        const std::complex<wide> a   = wide{1} + c[3] * zi + c[4] * zi2;
        return {std::norm(b) / std::norm(a),
                std::real((c[1] * zi + wide{2} * c[2] * zi2) / b) - std::real((c[3] * zi + wide{2} * c[4] * zi2) / a)};
    }

    /// The row of a state-variable section's words, from its frame's own equations solved at z:
    /// v1 = a2 s v0 / (g a2 + (1 - a1 - g a2) s + a1 s^2) and v2 = g v1 / s at s = (z - 1) / (z + 1).
    std::array<wide, 5> row_of_words(wide g, wide m0, wide m1, wide m2, wide a1, wide a2) {
        const wide h  = wide{1} - a1 - g * a2;
        const wide d0 = g * a2;
        const wide d2 = a1;
        const wide n0 = (m0 + m2) * d0;
        const wide n1 = m0 * h + m1 * a2;
        const wide n2 = m0 * d2;
        const wide a0 = d0 + h + d2;
        return {(n0 + n1 + n2) / a0, 2 * (n0 - n2) / a0, (n0 - n1 + n2) / a0, 2 * (d0 - d2) / a0, (d0 - h + d2) / a0};
    }

    template <typename T>
    class response_readers : public ::testing::Test {};

    using readers = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(response_readers, readers, );

    // A frequency's point is the tangent of pi f as p over q: exactly 0 over 1 at DC and a q of 0
    // at Nyquist, within the fit's error between, and the point of the folded frequency outside.
    // @relation(CAT-RESPONSE-KERNEL-001, scope=function)
    TYPED_TEST(response_readers, APointIsTheTangentOfItsFrequency) {
        using real                    = TypeParam;
        const response_point<real> dc = response_point_of(real{0});
        EXPECT_EQ(bits_of(dc.p), bits_of(real{0}));
        EXPECT_EQ(bits_of(dc.q), bits_of(real{1}));
        const response_point<real> nyquist = response_point_of(static_cast<real>(0.5));
        EXPECT_EQ(bits_of(nyquist.q), bits_of(real{0}));
        EXPECT_GT(nyquist.p, real{0});
        wide worst = 0;
        for (int i = 1; i < 4000; ++i) {
            const real                 f  = static_cast<real>(i) / static_cast<real>(8000);
            const response_point<real> at = response_point_of(f);
            const wide                 t  = std::tan(k_pi * static_cast<wide>(f));
            worst = std::fmax(worst, std::fabs(static_cast<wide>(at.p) / static_cast<wide>(at.q) / t - 1));
        }
        std::printf("a point's tangent, %s: within %.3Lg of the tangent, relative\n",
                    std::is_same<real, float>::value ? "float" : "double", worst);
        const wide bound = std::is_same<real, float>::value ? 3e-7L : 6e-16L;
        EXPECT_LT(worst, bound);
        for (const real f : {static_cast<real>(0.125), static_cast<real>(0.3125), static_cast<real>(0.4375)}) {
            const response_point<real> at = response_point_of(f);
            for (const real whole : {real{1}, real{2}, real{-1}, real{64}}) {
                const response_point<real> folded = response_point_of(f + whole);
                EXPECT_EQ(bits_of(folded.p), bits_of(at.p));
                EXPECT_EQ(bits_of(folded.q), bits_of(at.q));
            }
            const response_point<real> mirrored = response_point_of(real{1} - f);
            EXPECT_EQ(bits_of(mirrored.p), bits_of(-at.p));
            EXPECT_EQ(bits_of(mirrored.q), bits_of(at.q));
            const response_point<real> negative = response_point_of(-f);
            EXPECT_EQ(bits_of(negative.p), bits_of(-at.p));
            EXPECT_EQ(bits_of(negative.q), bits_of(at.q));
        }
        // A magnitude past what real counts frames to is a whole number of cycles.
        EXPECT_EQ(bits_of(response_point_of(static_cast<real>(1e30)).p), bits_of(real{0}));
    }

    /// The frequencies a section is read at beside its own corner.
    constexpr std::array<double, 9> k_read_at = {0.0, 1e-4, 0.003, 0.02, 0.11, 0.25, 0.37, 0.49, 0.5};

    // A biquad's row read by the kernel is its transfer function: the cookbook's nine responses at
    // corners from 0.002 to 0.45 and Qs from 0.3 to 30, read in double from the double rows at nine
    // frequencies and at the corner, against the row's own polynomials in long double.
    // @relation(CAT-RESPONSE-KERNEL-002, scope=function)
    TEST(response_kernel, ABiquadRowReadsItsTransferFunction) {
        wide worst_power = 0;
        wide worst_delay = 0;
        int  read        = 0;
        for (unsigned response = 0; response < 9; ++response) {
            for (const double frequency : {0.002, 0.01, 0.07, 0.2, 0.45}) {
                for (const double q : {0.3, 0.7071067811865476, 4.0, 30.0}) {
                    const auto design = catenae::biquad_design<double>::from_spec(
                        biquad_spec{static_cast<biquad_response>(response), frequency, q, 6.0});
                    ASSERT_TRUE(design.has_value());
                    const auto&               row = design->table()[0];
                    const s_section<double>   s   = section_of<double, double>(row);
                    const std::array<wide, 5> c   = {static_cast<wide>(row[0]), static_cast<wide>(row[1]),
                                                     static_cast<wide>(row[2]), static_cast<wide>(row[3]),
                                                     static_cast<wide>(row[4])};
                    for (std::size_t i = 0; i <= k_read_at.size(); ++i) {
                        const double                 f    = i < k_read_at.size() ? k_read_at[i] : frequency;
                        const response_terms<double> at   = response_terms_of(response_point_of(f));
                        const direct                 want = direct_of(c, static_cast<wide>(f));
                        if (want.power > 1e-20L) {
                            worst_power = std::fmax(
                                worst_power, std::fabs(static_cast<wide>(section_power(s, at)) / want.power - 1));
                            worst_delay =
                                std::fmax(worst_delay, std::fabs(static_cast<wide>(section_delay(s, at)) - want.delay)
                                                           / std::fmax(wide{1}, std::fabs(want.delay)));
                            ++read;
                        }
                    }
                }
            }
        }
        std::printf("a biquad row in double, %d readings: power within %.3Lg relative, delay within %.3Lg of the "
                    "larger of a frame and itself\n",
                    read, worst_power, worst_delay);
        EXPECT_GT(read, 1500);
        EXPECT_LT(worst_power, 1e-9L);
        EXPECT_LT(worst_delay, 1e-9L);
    }

    template <typename S>
    constexpr bool k_is_fixed = catenae::format_traits<S>::is_fixed_point;

    /// A state-variable design's words as long doubles: g, m0, m1, m2, a1 and a2 of section s.
    template <typename S, std::size_t Sections>
    std::array<wide, 5> row_of_section(const catenae::svf_design<S, Sections>& design, std::size_t s) {
        const auto&    row  = design.rows()[s];
        const auto&    held = design.derived()[s];
        constexpr wide q26  = k_is_fixed<S> ? 1.490116119384765625e-8L : 1.0L;
        constexpr wide q30  = k_is_fixed<S> ? 9.31322574615478515625e-10L : 1.0L;
        return row_of_words(static_cast<wide>(row[0]) * q26, static_cast<wide>(row[2]) * q26,
                            static_cast<wide>(row[3]) * q26, static_cast<wide>(row[4]) * q26,
                            static_cast<wide>(held[0]) * q30, static_cast<wide>(held[1]) * q30);
    }

    /// The largest errors of a state-variable design's sections read in R against its words' own
    /// transfer function, over the readings at which the section's power gain is at least `floor`:
    /// at a zero on the circle a relative error has no bound, and the delay there is the limit's.
    struct misses {
        wide floor = 0;
        wide power = 0;
        wide delay = 0;
        int  read  = 0;
    };

    template <typename R, typename S, std::size_t Sections>
    void read_against_words(const catenae::svf_design<S, Sections>& design, double corner, misses& worst) {
        using word = std::remove_cv_t<std::remove_reference_t<decltype(design.rows()[0][0])>>;
        for (std::size_t s = 0; s < Sections; ++s) {
            const s_section<R>        held = section_of_svf<R, word>(design.rows()[s], design.derived()[s]);
            const std::array<wide, 5> c    = row_of_section(design, s);
            for (std::size_t i = 0; i <= k_read_at.size(); ++i) {
                const double            f    = i < k_read_at.size() ? k_read_at[i] : corner;
                const response_terms<R> at   = response_terms_of(response_point_of(static_cast<R>(f)));
                const direct            want = direct_of(c, static_cast<wide>(static_cast<R>(f)));
                if (want.power >= worst.floor) {
                    worst.power =
                        std::fmax(worst.power, std::fabs(static_cast<wide>(section_power(held, at)) / want.power - 1));
                    worst.delay =
                        std::fmax(worst.delay, std::fabs(static_cast<wide>(section_delay(held, at)) - want.delay)
                                                   / std::fmax(wide{1}, std::fabs(want.delay)));
                    ++worst.read;
                }
            }
        }
    }

    template <typename R, typename S>
    misses svf_misses(double lowest, wide floor) {
        misses worst;
        worst.floor = floor;
        for (unsigned response = 0; response < 10; ++response) {
            for (const double frequency : {lowest, 0.01, 0.07, 0.2, 0.45}) {
                for (const double q : {0.3, 0.7071067811865476, 4.0, 30.0}) {
                    using real = typename catenae::svf_spec<S>::real;
                    const catenae::svf_spec<S> spec{static_cast<svf_response>(response),
                                                    static_cast<real>(frequency),
                                                    static_cast<real>(q),
                                                    real{0},
                                                    static_cast<real>(0.3),
                                                    real{6}};
                    const auto                 design = catenae::svf_design<S, 1>::from_spec(spec);
                    if (design.has_value()) {
                        read_against_words<R, S, 1>(*design, frequency, worst);
                    }
                    const auto four = catenae::svf_design<S, 4>::from_spec(spec.with_resonance(static_cast<real>(0.5)));
                    if (four.has_value()) {
                        read_against_words<R, S, 4>(*four, frequency, worst);
                    }
                }
            }
        }
        return worst;
    }

    // A state-variable section's held words read by the kernel are the section's transfer function:
    // the ten responses at one section and at four, at corners from 0.002 to 0.45, read in double
    // from double words and in float from Q5.26 and Q1.30 words, against the frame's own equations
    // solved in long double.
    // @relation(CAT-RESPONSE-KERNEL-003, scope=function)
    TEST(response_kernel, AStateVariableSectionReadsItsWords) {
        const misses in_double = svf_misses<double, double>(0.002, 1e-12L);
        std::printf("a state-variable section in double, %d readings: power within %.3Lg relative, delay within "
                    "%.3Lg of the larger of a frame and itself\n",
                    in_double.read, in_double.power, in_double.delay);
        EXPECT_GT(in_double.read, 3000);
        EXPECT_LT(in_double.power, 1e-9L);
        EXPECT_LT(in_double.delay, 1e-9L);
        const misses in_fixed = svf_misses<float, catenae::q31>(0.002, 1e-3L);
        std::printf("a q31 state-variable section in float, %d readings: power within %.3Lg relative, delay within "
                    "%.3Lg of the larger of a frame and itself\n",
                    in_fixed.read, in_fixed.power, in_fixed.delay);
        EXPECT_GT(in_fixed.read, 3000);
        EXPECT_LT(in_fixed.power, 2e-3L);
        EXPECT_LT(in_fixed.delay, 2e-3L);
    }

    // A float reading of float words: what single precision leaves of a section's delay, at corners
    // from 0.002 and from float's lowest, 1e-4.
    // @relation(CAT-RESPONSE-KERNEL-006, scope=function)
    TEST(response_kernel, AFloatReadingOfALowCornerIsCoarser) {
        const misses from_002 = svf_misses<float, float>(0.002, 1e-3L);
        const misses from_low = svf_misses<float, float>(1e-4, 1e-3L);
        std::printf("a float state-variable section in float, corners from 0.002, %d readings: power within %.3Lg "
                    "relative, delay within %.3Lg of the larger of a frame and itself\n",
                    from_002.read, from_002.power, from_002.delay);
        std::printf("the same, corners from 1e-4, %d readings: power within %.3Lg, delay within %.3Lg\n", from_low.read,
                    from_low.power, from_low.delay);
        EXPECT_LT(from_002.power, 2e-3L);
        EXPECT_LT(from_002.delay, 2e-3L);
        EXPECT_LT(from_low.power, 2e-2L);
        EXPECT_LT(from_low.delay, 2e-2L);
    }

    // Where a numerator is 0 at the point its delay is the limit there: a single zero at DC or at
    // Nyquist has half its corner's reciprocal, and a pair of zeros on the circle none.
    // @relation(CAT-RESPONSE-KERNEL-004, scope=function)
    TYPED_TEST(response_readers, AZeroOnTheCircleReadsItsLimit) {
        using real                         = TypeParam;
        const response_terms<real> dc      = response_terms_of(response_point_of(real{0}));
        const response_terms<real> nyquist = response_terms_of(response_point_of(static_cast<real>(0.5)));
        // s / (1 + s): a zero at DC, and no delay of its own there. 1 / (1 + s) has 1 / 2.
        const s_section<real> highpass = {{real{0}, real{1}, real{0}}, {real{1}, real{1}, real{0}}};
        EXPECT_EQ(bits_of(section_delay(highpass, dc)), bits_of(static_cast<real>(0.5)));
        // (s + 3 s^2) / (1 + s): the zero at DC leaves c2 / (2 c1) = 3 / 2 of the numerator's own.
        const s_section<real> lifted = {{real{0}, real{1}, real{3}}, {real{1}, real{1}, real{0}}};
        EXPECT_EQ(bits_of(section_delay(lifted, dc)), bits_of(static_cast<real>(0.5 - 1.5)));
        // (5 + s) / (1 + s + s^2) at Nyquist: c0 / (2 c1) = 5 / 2 against the denominator's 1 / 2.
        const s_section<real> shelf = {{real{5}, real{1}, real{0}}, {real{1}, real{1}, real{1}}};
        EXPECT_EQ(bits_of(section_delay(shelf, nyquist)), bits_of(static_cast<real>(0.5 - 2.5)));
        // A notch at a quarter of the rate, (1 + s^2) / (1 + s + s^2): the numerator has no middle
        // term and no delay, at its zero or beside it.
        const s_section<real> notch = {{real{1}, real{0}, real{1}}, {real{1}, real{1}, real{1}}};
        for (const real f : {static_cast<real>(0.25), static_cast<real>(0.2), static_cast<real>(0.3)}) {
            const response_terms<real> at = response_terms_of(response_point_of(f));
            EXPECT_EQ(
                bits_of(section_delay(notch, at)),
                bits_of(catenae::detail::denominator_delay(notch.d, catenae::detail::quadratic_read(notch.d, at), at)));
        }
        // A pair of zeros a rounding off the circle, (1 + e s + s^2), reads 0 at its corner and not
        // the spike of a zero the point only just misses.
        const real                 tiny    = std::numeric_limits<real>::epsilon() * static_cast<real>(0.25);
        const s_section<real>      near    = {{real{1}, tiny, real{1}}, {real{1}, real{1}, real{1}}};
        const response_terms<real> quarter = response_terms_of(response_point<real>{real{1}, real{1}});
        EXPECT_EQ(bits_of(section_delay(near, quarter)),
                  bits_of(catenae::detail::denominator_delay(near.d, catenae::detail::quadratic_read(near.d, quarter),
                                                             quarter)));
    }

    // The power and the delay read at once are the two read apart, bit for bit, and a cascade's
    // delay is its sections' added from 0 in the order they run.
    // @relation(CAT-RESPONSE-KERNEL-005, scope=function)
    TYPED_TEST(response_readers, BothAtOnceAreTheTwoApart) {
        using real = TypeParam;
        int read   = 0;
        for (unsigned response = 0; response < 9; ++response) {
            for (const double frequency : {0.002, 0.07, 0.45}) {
                const auto design = catenae::biquad_design<double>::from_spec(
                    biquad_spec{static_cast<biquad_response>(response), frequency, 2.0, -9.0});
                ASSERT_TRUE(design.has_value());
                const std::array<s_section<real>, 2> pair = {section_of<real, double>(design->table()[0]),
                                                             section_of<real, double>(design->table()[0])};
                for (const double f : k_read_at) {
                    const response_terms<real> at   = response_terms_of(response_point_of(static_cast<real>(f)));
                    const auto                 both = section_read(pair[0], at);
                    EXPECT_EQ(bits_of(both.power), bits_of(section_power(pair[0], at)));
                    EXPECT_EQ(bits_of(both.delay), bits_of(section_delay(pair[0], at)));
                    const real one = section_delay(pair[0], at);
                    EXPECT_EQ(bits_of(sections_delay(pair.data(), 2, at)), bits_of((real{0} + one) + one));
                    ++read;
                }
            }
        }
        EXPECT_EQ(read, 243);
    }

} // namespace
