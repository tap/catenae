/// @file test_response_kernel.cpp
/// @brief The response kernel (include/catenae/detail/response_kernel.h), and that every design's
/// nominal latency is the kernel's reading of the words the design holds, bit for bit.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cfloat>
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

#include "../src/latency_scan.h"
#include "catenae/biquad_design.h"
#include "catenae/detail/response_kernel.h"
#include "catenae/loudness_design.h"
#include "catenae/svf_controlled_design.h"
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

    /// A bound on a reading in double. Where long double is no wider than double (the Arm boards,
    /// MSVC, AppleClang on arm64) the closed form it is held to rounds as coarsely as the reading,
    /// and the test allows `narrow` for both.
    constexpr wide against_wide(wide bound, wide narrow) {
        return LDBL_MANT_DIG > DBL_MANT_DIG ? bound : narrow;
    }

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
            // Past a quarter the cotangent of what is left to a half, exact in real: pi f itself
            // rounds by more of the tangent the nearer it is to Nyquist.
            const wide t = f <= static_cast<real>(0.25) ? std::tan(k_pi * static_cast<wide>(f))
                                                        : 1 / std::tan(k_pi * (wide{0.5L} - static_cast<wide>(f)));
            worst        = std::fmax(worst, std::fabs(static_cast<wide>(at.p) / static_cast<wide>(at.q) / t - 1));
        }
        std::printf("a point's tangent, %s: within %.3Lg of the tangent, relative\n",
                    std::is_same<real, float>::value ? "float" : "double", worst);
        const wide bound = std::is_same<real, float>::value ? 3e-7L : against_wide(6e-16L, 1.2e-15L);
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
        // At an odd multiple of a half p has the frequency's own sign, a cycle apart or not, and a section reads the
        // same by either.
        const auto section = section_of<real, double>(biquad_row<double>{0.3, 0.2, 0.1, -0.5, 0.25});
        for (const real half : {static_cast<real>(0.5), static_cast<real>(1.5), static_cast<real>(4.5)}) {
            const response_point<real> above = response_point_of(half);
            const response_point<real> below = response_point_of(-half);
            EXPECT_EQ(bits_of(above.p), bits_of(nyquist.p));
            EXPECT_EQ(bits_of(above.q), bits_of(real{0}));
            EXPECT_EQ(bits_of(below.p), bits_of(-nyquist.p));
            EXPECT_EQ(bits_of(below.q), bits_of(real{0}));
            EXPECT_EQ(bits_of(section_power(section, response_terms_of(above))),
                      bits_of(section_power(section, response_terms_of(below))));
            EXPECT_EQ(bits_of(section_delay(section, response_terms_of(above))),
                      bits_of(section_delay(section, response_terms_of(below))));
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
        EXPECT_LT(worst_power, against_wide(1e-9L, 1e-8L));
        EXPECT_LT(worst_delay, against_wide(1e-9L, 1e-8L));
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
        EXPECT_LT(in_double.power, against_wide(1e-9L, 1e-8L));
        EXPECT_LT(in_double.delay, against_wide(1e-9L, 1e-8L));
        const misses in_fixed = svf_misses<float, catenae::q31>(0.002, 1e-3L);
        std::printf("a q31 state-variable section in float, %d readings: power within %.3Lg relative, delay within "
                    "%.3Lg of the larger of a frame and itself\n",
                    in_fixed.read, in_fixed.power, in_fixed.delay);
        EXPECT_GT(in_fixed.read, 3000);
        EXPECT_LT(in_fixed.power, 1e-5L);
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
        EXPECT_LT(from_002.power, 1e-5L);
        EXPECT_LT(from_002.delay, 2e-3L);
        EXPECT_LT(from_low.power, 1e-5L);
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
        // A pair of zeros a rounding off the circle, (1 + e s + s^2), has its own delay at its corner,
        // (1 + 1) / (2 e) (1 + 1), and not the limit of a pair on it.
        const real                 tiny    = std::numeric_limits<real>::epsilon() * static_cast<real>(0.25);
        const s_section<real>      near    = {{real{1}, tiny, real{1}}, {real{1}, real{1}, real{1}}};
        const response_terms<real> quarter = response_terms_of(response_point<real>{real{1}, real{1}});
        EXPECT_EQ(bits_of(section_delay(near, quarter)),
                  bits_of(catenae::detail::denominator_delay(near.d, catenae::detail::quadratic_read(near.d, quarter),
                                                             quarter)
                          - real{2} / tiny));
        // Where the squares of a numerator that is not 0 leave the type's range, its delay is the one it
        // has: s (1 + s) beside DC, and the same numerator scaled to the ends of the range.
        const s_section<real> far = {{real{0}, real{1}, real{1}}, {real{1}, real{1}, real{0}}};
        for (const real f : {static_cast<real>(1e-20), static_cast<real>(1e-30)}) {
            EXPECT_EQ(bits_of(section_delay(far, response_terms_of(response_point_of(f)))),
                      bits_of(static_cast<real>(0.5 - 0.5)));
        }
        const response_terms<real> at    = response_terms_of(response_point_of(static_cast<real>(0.125)));
        const s_section<real>      plain = {{real{2}, real{1}, real{1}}, {real{1}, real{1}, real{1}}};
        for (const real scale :
             {std::numeric_limits<real>::min() * real{4}, std::numeric_limits<real>::max() / real{16}}) {
            const s_section<real> scaled = {{real{2} * scale, scale, scale}, plain.d};
            EXPECT_NEAR(section_delay(scaled, at), section_delay(plain, at),
                        static_cast<real>(8) * std::numeric_limits<real>::epsilon());
        }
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

    /// The kernel's reading of a biquad design's rows at f, in double, as a float: what the design
    /// states as its nominal latency.
    template <typename S, std::size_t K>
    float reading_of(const catenae::biquad_design<S, K>& design, double f) {
        using word = typename catenae::biquad_design<S, K>::coefficient_type;
        std::array<s_section<double>, K> held{};
        for (std::size_t s = 0; s < K; ++s) {
            held[s] = section_of<double, word>(design.table()[s]);
        }
        return static_cast<float>(sections_delay(held.data(), K, response_terms_of(response_point_of(f))));
    }

    /// The same of a state-variable design's words, in the type its designer reads in: double for a
    /// double design, float for every other.
    template <typename S, std::size_t Sections>
    float reading_of(const catenae::svf_design<S, Sections>& design, typename catenae::svf_spec<S>::real f) {
        using real = typename catenae::svf_spec<S>::real;
        using word = std::remove_cv_t<std::remove_reference_t<decltype(design.rows()[0][0])>>;
        std::array<s_section<real>, Sections> held{};
        for (std::size_t s = 0; s < Sections; ++s) {
            held[s] = section_of_svf<real, word>(design.rows()[s], design.derived()[s]);
        }
        return static_cast<float>(sections_delay(held.data(), Sections, response_terms_of(response_point_of(f))));
    }

    // --- The deviation, by the rule as it is stated: every point listed, sorted and read --------

    /// A tangent's terms, as the scan reads a point: p over q with the larger of them 1.
    template <typename R>
    response_terms<R> terms_at(R t) {
        return response_terms_of(t <= R{1} ? response_point<R>{t, R{1}} : response_point<R>{R{1}, R{1} / t});
    }

    constexpr std::array<float, 9> k_across = {-1.0f, -0.5f, -0.25f, -0.125f, 0.0f, 0.125f, 0.25f, 0.5f, 1.0f};

    bool beside(float a, float b) {
        const float ratio = a / b;
        return ratio > 0.957603281f && ratio < 1.044273782f; // a 16th of an octave
    }

    /// The 65 points of a grid about a centre: 2^(j / 8) of it, j from -32 to 32.
    void grid_about(float centre, std::vector<float>& points) {
        constexpr std::array<float, 8> octave = {1.0f,
                                                 1.0905077326652577f,
                                                 1.189207115002721f,
                                                 1.2968395546510096f,
                                                 1.4142135623730951f,
                                                 1.5422108254079407f,
                                                 1.681792830507429f,
                                                 1.8340080864093424f};
        for (int i = 0; i < 65; ++i) {
            points.push_back(centre * (octave[static_cast<std::size_t>(i % 8)] * std::ldexp(1.0f, i / 8 - 4)));
        }
    }

    /// The corners of a quadratic's real roots that bring a grid: both real and apart, neither
    /// within a 16th of an octave of the quadratic's own corner.
    template <typename R>
    std::array<float, 2> real_roots(const std::array<R, 3>& q) {
        std::array<float, 2> out   = {0.0f, 0.0f};
        const R              c0    = std::fabs(q[0]);
        const R              c1    = std::fabs(q[1]);
        const R              c2    = std::fabs(q[2]);
        const R              under = c1 * c1 - static_cast<R>(4) * q[0] * q[2];
        if (!(c1 > R{0}) || !(under > R{0})) {
            return out;
        }
        const R     half   = (c1 + std::sqrt(under)) / R{2};
        const float corner = c0 > R{0} && c2 > R{0} ? static_cast<float>(std::sqrt(c0 / c2)) : 0.0f;
        const auto  keep   = [corner](R x) {
            const auto f = static_cast<float>(x);
            return f > 0.0f && f < std::numeric_limits<float>::max() && !(corner > 0.0f && beside(f, corner)) ? f
                                                                                                                 : 0.0f;
        };
        out[0] = keep(c0 / half);
        out[1] = c2 > R{0} ? keep(half / c2) : 0.0f;
        return out;
    }

    /// A section's own points but its grid's into `points`: across its corner, beside its peak and
    /// across its numerator's zeros. Returns its corner.
    template <typename R>
    float points_beside(const s_section<R>& s, std::vector<float>& points) {
        float   corner = 1.0f;
        float   width  = 1.0f;
        const R across = s.d[0] * s.d[2];
        if (across > R{0}) {
            const R k = s.d[1] / std::sqrt(across);
            corner    = static_cast<float>(std::sqrt(s.d[0] / s.d[2]));
            width     = static_cast<float>(k < R{1} ? k : R{1});
            if (k * k < R{2}) {
                const auto peak = static_cast<float>(std::sqrt(R{1} - k * k / R{2}));
                points.push_back(corner * peak);
                points.push_back(corner / peak);
            }
        }
        for (const float a : k_across) {
            points.push_back(corner * (1.0f + a * width));
        }
        const R zeros = s.n[0] * s.n[2];
        if (zeros > R{0}) {
            const R    k          = std::fabs(s.n[1]) / std::sqrt(zeros);
            const auto zero       = static_cast<float>(std::sqrt(s.n[0] / s.n[2]));
            const auto wide_of_it = static_cast<float>(k < R{1} ? k : R{1});
            for (const float a : k_across) {
                points.push_back(zero * (1.0f + a * wide_of_it));
            }
        }
        return corner;
    }

    /// A grid about `centre` into `points`, unless a grid already brought is beside it.
    inline void grid_unless_beside(float centre, std::vector<float>& centres, std::vector<float>& points) {
        for (const float c : centres) {
            if (beside(centre, c)) {
                return;
            }
        }
        centres.push_back(centre);
        grid_about(centre, points);
    }

    /// Every point of the scan above 0, ascending, each once.
    template <typename R>
    std::vector<float> points_of(const std::vector<s_section<R>>& sections) {
        std::vector<float> points;
        std::vector<float> centres; // of the grids brought so far
        // A section's grid, unless an earlier section's grid is beside its corner.
        for (const s_section<R>& s : sections) {
            grid_unless_beside(points_beside(s, points), centres, points);
        }
        // Then each real root's grid, unless a section's grid or an earlier root's is beside it.
        for (const s_section<R>& s : sections) {
            const std::array<float, 2> poles = real_roots(s.d);
            const std::array<float, 2> nulls = real_roots(s.n);
            for (const float root : {poles[0], poles[1], nulls[0], nulls[1]}) {
                if (root > 0.0f) {
                    grid_unless_beside(root, centres, points);
                }
            }
        }
        std::vector<float> kept;
        for (const float t : points) {
            if (t > 0.0f && t < std::numeric_limits<float>::max()) {
                kept.push_back(t);
            }
        }
        std::sort(kept.begin(), kept.end());
        kept.erase(std::unique(kept.begin(), kept.end()), kept.end());
        return kept;
    }

    /// The deviation by the rule: the largest gain over every point, DC and Nyquist; the band at
    /// 0.4921875 of it; the delay's largest departure from the nominal over the band's points and
    /// at each edge, found by 24 bisections between the two neighbours it lies between.
    template <typename R>
    float deviation_by_rule(const std::vector<s_section<R>>& sections, R nominal, bool everywhere) {
        const auto power = [&](const response_terms<R>& at) {
            return catenae::detail::sections_power(sections.data(), sections.size(), at);
        };
        const auto apart = [&](const response_terms<R>& at) {
            return std::fabs(sections_delay(sections.data(), sections.size(), at) - nominal);
        };
        const response_terms<R>  dc      = {R{1}, R{0}, R{0}, static_cast<R>(0.5)};
        const response_terms<R>  nyquist = {R{0}, R{1}, R{0}, static_cast<R>(0.5)};
        const std::vector<float> points  = points_of(sections);
        R                        most    = std::fmax(power(dc), power(nyquist));
        for (const float t : points) {
            most = std::fmax(most, power(terms_at(static_cast<R>(t))));
        }
        const R    floor = everywhere ? R{0} : static_cast<R>(0.4921875) * most;
        const auto in    = [&](const response_terms<R>& at) { return everywhere || power(at) >= floor; };
        const auto edge  = [&](R inside, R outside) {
            for (int pass = 0; pass < 24; ++pass) {
                const R mid                                        = std::sqrt(inside * outside);
                (power(terms_at(mid)) >= floor ? inside : outside) = mid;
            }
            return apart(terms_at(inside));
        };
        R    worst  = R{0};
        bool was_in = in(dc);
        if (was_in) {
            worst = apart(dc);
        }
        R before = R{0};
        for (std::size_t i = 0; i < points.size(); ++i) {
            const R    x    = static_cast<R>(points[i]);
            const bool here = in(terms_at(x));
            if (here) {
                worst = std::fmax(worst, apart(terms_at(x)));
            }
            if (here != was_in) {
                const R below = i == 0 ? x * static_cast<R>(0x1p-40f) : before;
                worst         = std::fmax(worst, here ? edge(x, below) : edge(below, x));
            }
            before = x;
            was_in = here;
        }
        const bool last = in(nyquist);
        if (last) {
            worst = std::fmax(worst, apart(nyquist));
        }
        if (!points.empty() && last != was_in) {
            const R above = before / static_cast<R>(0x1p-40f);
            worst         = std::fmax(worst, was_in ? edge(before, above) : edge(above, before));
        }
        return static_cast<float>(worst);
    }

    /// The scan itself over a list of sections, their nominal read at `reference`, against the rule.
    template <typename R>
    void scans_by_the_rule(const std::vector<s_section<R>>& sections, R reference, const char* name) {
        const response_point<R>      at   = response_point_of(reference);
        const catenae::stage_latency read = catenae::detail::scanned_latency<8, R>(
            span<const s_section<R>>(sections.data(), sections.size()), at, false);
        const R nominal = sections_delay(sections.data(), sections.size(), response_terms_of(at));
        EXPECT_EQ(bits_of(read.nominal), bits_of(static_cast<float>(nominal))) << name;
        EXPECT_EQ(bits_of(read.deviation), bits_of(deviation_by_rule(sections, nominal, false))) << name;
    }

    // The scan walks its points once where it can, by the floor of a likely largest gain, and a
    // second time where that walk's answer would be wrong: where it let in a point that the largest
    // gain's floor does not, and where the band has more edges than it keeps. Of 397,144 single
    // sections drawn at random 4 were answered wrongly without the first condition, and of 40,000
    // cascades of four to six resonances 7 without the second. These are the sections of such
    // designs by their numbers: three morphs, and two cascades of four resonances whose tops stand
    // near enough for eight edges. In each the first walk's answer is another than the rule's.
    // @relation(CAT-LATENCY-SCAN-001, CAT-LATENCY-SCAN-002, scope=function)
    TEST(latency_scan, ASecondWalkIsMadeWhereTheFirstWouldBeWrong) {
        using one  = s_section<float>;
        using four = s_section<double>;
        scans_by_the_rule<float>(
            {one{{0x0p+0f, 0x1.69688cp-7f, 0x1.c5b1b2p-4f}, {0x1.55074ap-13f, 0x1.60d678p-5f, 0x1.e9dd48p-1f}}}, 0.0f,
            "a morph at 0.00415");
        scans_by_the_rule<float>(
            {one{{0x0p+0f, 0x1.a66424p-3f, 0x1.644bb4p-6f}, {0x1.42daecp-2f, 0x1.049aeap-1f, 0x1.67de7cp-3f}}}, 0.0f,
            "a morph at 0.296");
        scans_by_the_rule<float>(
            {one{{0x0p+0f, 0x1.60614cp-3f, 0x1.2d8eb8p-5f}, {0x1.8d1ee8p-2f, 0x1.e335bcp-2f, 0x1.1f56b8p-3f}}}, 0.0f,
            "a morph at 0.328");
        scans_by_the_rule<double>({four{{0x1.d4471297f411ep-1, 0x1.587f30ebfb4a8p-2, 0x1.864753b84c32cp+1},
                                        {0x1.d4471297f411fp-1, 0x1.29b9e86db232p-5, 0x1.864753b84c32cp+1}},
                                   four{{0x1.03b30bf64efp-8, 0x1.0bdfa4eac962p-4, 0x1.fe98885d49572p+1},
                                        {0x1.03b30bf64efp-8, 0x1.cb3c397702ep-8, 0x1.fe98885d49572p+1}},
                                   four{{0x1.04fba1c2ce9p-9, 0x1.f108bb82804ep-5, 0x1.ff0bdf0cc2cbep+1},
                                        {0x1.04fba1c2ce8p-9, 0x1.65c4159901p-8, 0x1.ff0bdf0cc2cbep+1}},
                                   four{{0x1.3c7f6b0f7376ap+0, 0x1.a155626b79c4p-2, 0x1.5cc12a97efda9p+1},
                                        {0x1.3c7f6b0f7376ap+0, 0x1.3fc7f8159a8ap-5, 0x1.5cc12a97efda8p+1}}},
                                  0x1.d5099affdbcp-8, "four resonances, read at 0.00716");
        scans_by_the_rule<double>({four{{0x1.205170776ed1ep+0, 0x1.27e1faa4e2e84p-2, 0x1.6c78c03eaaac1p+1},
                                        {0x1.205170776ed1fp+0, 0x1.af43c2cef578p-6, 0x1.6c78c03eaaac2p+1}},
                                   four{{0x1.15e3fb3f5c324p-3, 0x1.a7a964a36506p-5, 0x1.ee01162ff2ffap+1},
                                        {0x1.15e3fb3f5c328p-3, 0x1.4154382e7a6p-8, 0x1.ee01162ff2ffap+1}},
                                   four{{0x1.7435a7434e6p-10, 0x1.0acc084381bap-5, 0x1.ff5539e75a1a3p+1},
                                        {0x1.7435a7434e8p-10, 0x1.f0fd8ef5fp-9, 0x1.ff5539e75a1a3p+1}},
                                   four{{0x1.91b30f2ad14dp-3, 0x1.4c16000c2af4p-4, 0x1.e5b220a768c2bp+1},
                                        {0x1.91b30f2ad14d4p-3, 0x1.32ae65ea2878p-7, 0x1.e5b220a768c2bp+1}}},
                                  0x1.e3161de9fc4fp-5, "four resonances, read at 0.0590");
    }

    template <typename S, std::size_t K>
    std::vector<s_section<double>> sections_of(const catenae::biquad_design<S, K>& design) {
        using word = typename catenae::biquad_design<S, K>::coefficient_type;
        std::vector<s_section<double>> held;
        for (std::size_t s = 0; s < K; ++s) {
            held.push_back(section_of<double, word>(design.table()[s]));
        }
        return held;
    }

    template <typename S, std::size_t Sections>
    std::vector<s_section<typename catenae::svf_spec<S>::real>>
    sections_of(const catenae::svf_design<S, Sections>& design) {
        using real = typename catenae::svf_spec<S>::real;
        using word = std::remove_cv_t<std::remove_reference_t<decltype(design.rows()[0][0])>>;
        std::vector<s_section<real>> held;
        for (std::size_t s = 0; s < Sections; ++s) {
            held.push_back(section_of_svf<real, word>(design.rows()[s], design.derived()[s]));
        }
        return held;
    }

    /// Whether a design's stated deviation is the rule's, bit for bit; `reference` is where its
    /// nominal is read.
    template <typename Design, typename F>
    bool states_the_rule(const Design& design, F reference, bool everywhere) {
        const auto sections = sections_of(design);
        using real          = std::remove_cv_t<std::remove_reference_t<decltype(sections[0].d[0])>>;
        const real nominal  = sections_delay(sections.data(), sections.size(),
                                             response_terms_of(response_point_of(static_cast<real>(reference))));
        return bits_of(design.latency().deviation) == bits_of(deviation_by_rule(sections, nominal, everywhere));
    }

    template <typename T>
    class held_latency_formats : public ::testing::Test {};

    using every_format = ::testing::Types<float, double, catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(held_latency_formats, every_format, );

    double reference_of(const biquad_spec& spec) {
        if (spec.response == biquad_response::highpass) {
            return 0.5;
        }
        return spec.response == biquad_response::bandpass_skirt || spec.response == biquad_response::bandpass_peak
                   ? spec.frequency
                   : 0.0;
    }

    // A cookbook design's nominal latency is the kernel's reading, in double, of the rows the
    // design holds, at its reference: the same bits, in every format and at every design made of
    // the nine responses at seven corners, four Qs and three gains.
    // @relation(CAT-BIQUAD-DESIGN-014, CAT-LATENCY-SCAN-001, CAT-LATENCY-SCAN-002, scope=function)
    TYPED_TEST(held_latency_formats, ACookbookDesignsNominalIsTheReadingOfItsRows) {
        using sample = TypeParam;
        int made     = 0;
        int differ   = 0;
        int unruly   = 0;
        for (unsigned response = 0; response < 9; ++response) {
            for (const double frequency : {1e-4, 1e-3, 0.01, 0.1, 0.25, 0.4, 0.49}) {
                for (const double q : {0.1, 0.7071067811865476, 4.0, 40.0}) {
                    for (const double gain_db : {-6.0, 3.0, 12.0}) {
                        const biquad_spec spec{static_cast<biquad_response>(response), frequency, q, gain_db};
                        const auto        design = catenae::biquad_design<sample>::from_spec(spec);
                        if (!design.has_value()) {
                            continue;
                        }
                        ++made;
                        differ +=
                            bits_of(design->latency().nominal) != bits_of(reading_of(*design, reference_of(spec)));
                        const bool everywhere = spec.response == biquad_response::allpass
                                                || spec.response == biquad_response::peaking
                                                || spec.response == biquad_response::low_shelf
                                                || spec.response == biquad_response::high_shelf;
                        unruly += !states_the_rule(*design, reference_of(spec), everywhere);
                    }
                }
            }
        }
        std::printf("cookbook designs made: %d, whose nominal is not the reading: %d, whose deviation is not the "
                    "rule's: %d\n",
                    made, differ, unruly);
        EXPECT_GT(made, 300);
        EXPECT_EQ(differ, 0);
        EXPECT_EQ(unruly, 0);
    }

    template <typename S, std::size_t Order>
    void butterworths(int& made, int& differ, int& unruly) {
        for (const double cutoff : {1e-4, 1e-3, 0.01, 0.1, 0.25, 0.4, 0.49}) {
            const auto design = catenae::butterworth_design<S, Order>::from_spec(catenae::butterworth_spec{cutoff});
            if (design.has_value()) {
                ++made;
                differ += bits_of(design->latency().nominal) != bits_of(reading_of(*design, 0.0));
                unruly += !states_the_rule(*design, 0.0, false);
            }
        }
    }

    // A Butterworth's nominal latency is the reading of its rows at DC, and the K-weighting's of
    // its rows at 997 Hz: the same bits in every format, at orders 2 to 16 and at five rates.
    // @relation(CAT-BIQUAD-DESIGN-014, CAT-K-WEIGHTING-003, CAT-LATENCY-SCAN-002, scope=function)
    TYPED_TEST(held_latency_formats, AButterworthsAndTheKWeightingsNominalIsTheReadingOfTheirRows) {
        using sample = TypeParam;
        int made     = 0;
        int differ   = 0;
        int unruly   = 0;
        butterworths<sample, 2>(made, differ, unruly);
        butterworths<sample, 4>(made, differ, unruly);
        butterworths<sample, 6>(made, differ, unruly);
        butterworths<sample, 8>(made, differ, unruly);
        butterworths<sample, 16>(made, differ, unruly);
        EXPECT_GT(made, 20);
        EXPECT_EQ(differ, 0);
        int weighted = 0;
        for (const double rate : {32000.0, 44100.0, 48000.0, 96000.0, 192000.0}) {
            const auto design = catenae::k_weighting_design<sample>::from_spec(catenae::loudness_spec{rate});
            if (design.has_value()) {
                ++weighted;
                differ += bits_of(design->latency().nominal) != bits_of(reading_of(*design, 997.0 / rate));
                unruly += !states_the_rule(*design, 997.0 / rate, false);
            }
        }
        std::printf("Butterworths made: %d, K-weightings: %d, whose nominal is not the reading: %d, whose deviation "
                    "is not the rule's: %d\n",
                    made, weighted, differ, unruly);
        EXPECT_GT(weighted, 0); // q15 refuses the rates whose shelf its Q2.14 row cannot hold
        EXPECT_EQ(differ, 0);
        EXPECT_EQ(unruly, 0);
    }

    template <typename S>
    typename catenae::svf_spec<S>::real reference_of(const catenae::svf_spec<S>& spec) {
        using real = typename catenae::svf_spec<S>::real;
        if (spec.response == svf_response::highpass) {
            return static_cast<real>(0.5);
        }
        const bool at_corner = spec.response == svf_response::bandpass
                               || (spec.response == svf_response::morph && spec.position <= static_cast<real>(0.5));
        return at_corner ? spec.frequency : real{0};
    }

    /// One spec's design, where it is made: whether its nominal is the reading and its deviation
    /// the rule's.
    template <typename S, std::size_t Sections>
    void state_variable(const catenae::svf_spec<S>& spec, int& made, int& differ, int& unruly) {
        const auto design = catenae::svf_design<S, Sections>::from_spec(spec);
        if (!design.has_value()) {
            return;
        }
        ++made;
        differ += bits_of(design->latency().nominal) != bits_of(reading_of(*design, reference_of(spec)));
        const bool everywhere = spec.response == svf_response::allpass || spec.response == svf_response::bell
                                || spec.response == svf_response::low_shelf
                                || spec.response == svf_response::high_shelf;
        unruly += !states_the_rule(*design, reference_of(spec), everywhere);
    }

    /// The lowest corner the designs are made at. A fixed-point designer counts over the frames of
    /// its tail, which under an emulator is minutes at a low corner.
    template <typename S>
    constexpr double lowest_corner =
#if defined(CATENAE_TEST_EMULATED)
        catenae::format_traits<S>::is_fixed_point ? 0.01 : 1e-4;
#else
        1e-4;
#endif

    template <typename S, std::size_t Sections>
    void state_variables(int& made, int& differ, int& unruly) {
        using real = typename catenae::svf_spec<S>::real;
        for (unsigned response = 0; response < 10; ++response) {
            for (const double frequency : {1e-4, 1e-3, 0.01, 0.1, 0.25, 0.4, 0.49}) {
                if (frequency < lowest_corner<S>) {
                    continue;
                }
                for (const double q : {0.1, 0.7071067811865476, 4.0, 40.0}) {
                    for (const double position : {0.2, 0.8}) {
                        const catenae::svf_spec<S> spec{static_cast<svf_response>(response),
                                                        static_cast<real>(frequency),
                                                        static_cast<real>(q),
                                                        static_cast<real>(q > 1.0 ? 0.6 : 0.0),
                                                        static_cast<real>(position),
                                                        static_cast<real>(position > 0.5 ? 9.0 : -6.0)};
                        state_variable<S, Sections>(spec, made, differ, unruly);
                    }
                }
            }
        }
    }

    // A state-variable design's nominal latency is the kernel's reading of its held words at its
    // reference, in double for a double design and in float for every other: the same bits, at
    // one to four sections.
    // @relation(CAT-SVF-DESIGN-033, CAT-LATENCY-SCAN-001, CAT-LATENCY-SCAN-002, scope=function)
    TYPED_TEST(held_latency_formats, AStateVariableDesignsNominalIsTheReadingOfItsWords) {
        using sample = TypeParam;
        int made     = 0;
        int differ   = 0;
        int unruly   = 0;
        state_variables<sample, 1>(made, differ, unruly);
        const int one = made;
        state_variables<sample, 2>(made, differ, unruly);
        state_variables<sample, 3>(made, differ, unruly);
        state_variables<sample, 4>(made, differ, unruly);
        std::printf("state-variable designs made: %d at one section, %d at two to four, whose nominal is not the "
                    "reading: %d, whose deviation is not the rule's: %d\n",
                    one, made - one, differ, unruly);
        EXPECT_GT(one, 200);
        EXPECT_GT(made - one, 100);
        EXPECT_EQ(differ, 0);
        EXPECT_EQ(unruly, 0);
    }

    // A controlled design's nominal latency is its design's at rest, the reading of those words,
    // in every format: the same bits.
    // @relation(CAT-SVF-CONTROLLED-DESIGN-012, scope=function)
    TYPED_TEST(held_latency_formats, AControlledDesignsNominalIsItsDesignsAtRest) {
        using sample = TypeParam;
        using real   = typename catenae::svf_spec<sample>::real;
        int made     = 0;
        for (unsigned response = 0; response < 10; ++response) {
            for (const double frequency : {0.01, 0.05, 0.2}) {
                const catenae::svf_spec<sample>          spec{static_cast<svf_response>(response),
                                                     static_cast<real>(frequency),
                                                     static_cast<real>(0.7071067811865476),
                                                     real{0},
                                                     static_cast<real>(0.3),
                                                     static_cast<real>(3.0)};
                const catenae::svf_control_range<sample> range{static_cast<real>(frequency / 4),
                                                               static_cast<real>(0.3)};
                const auto design = catenae::svf_controlled_design<sample, 1>::from_spec(spec, range);
                if (!design.has_value()) {
                    continue;
                }
                ++made;
                EXPECT_EQ(bits_of(design->latency().nominal), bits_of(design->design().latency().nominal));
                EXPECT_EQ(bits_of(design->latency().nominal),
                          bits_of(reading_of(design->design(), reference_of(spec))));
                EXPECT_GE(design->latency().deviation, design->design().latency().deviation);
            }
        }
        std::printf("controlled designs made: %d\n", made);
        EXPECT_GT(made, 12);
    }

    /// The report points of a range, as CAT-SVF-CONTROLLED-DESIGN-006 lists them, and the rest
    /// corner ahead of them.
    template <typename R>
    std::vector<R> corners_reported(R rest, R lowest, R highest) {
        std::vector<R> at     = {rest, lowest, highest};
        R              octave = highest;
        for (int j = 1;; ++j) {
            octave        = j % 2 == 0 ? octave * static_cast<R>(0.5) : octave;
            const R point = j % 2 == 0 ? octave : octave * static_cast<R>(0.70710678118654752);
            if (!(point > lowest)) {
                break;
            }
            at.push_back(point);
        }
        if (lowest < static_cast<R>(0.25) && static_cast<R>(0.25) < highest) {
            at.push_back(static_cast<R>(0.25));
        }
        return at;
    }

    /// A floating controlled design's sections with its control held at a corner: the design's rows
    /// with the fit's `g`, as its stage runs them.
    template <typename S, std::size_t Sections>
    std::vector<s_section<S>> running_at(const catenae::svf_controlled_design<S, Sections>& design, S corner) {
        std::vector<s_section<S>> held;
        for (auto row : design.design().rows()) {
            row[0] = catenae::svf_fit_g(corner + corner) * design.factor();
            held.push_back(section_of_svf<S, S>(row, catenae::detail::svf_derived(row[0], row[1])));
        }
        return held;
    }

    /// The stated deviation against the least that covers the running words' latency, each read by
    /// the kernel and the rule, at rest and at every report point.
    template <typename S, std::size_t Sections>
    void covers_what_runs(const catenae::svf_spec<S>& spec, S lowest, S highest) {
        const auto design = catenae::svf_controlled_design<S, Sections>::from_spec(
            spec, catenae::svf_control_range<S>{lowest, highest});
        ASSERT_TRUE(design.has_value());
        const bool everywhere = spec.response == svf_response::bell;
        float      need       = design->design().latency().deviation;
        for (const S corner : corners_reported<S>(spec.frequency, lowest, highest)) {
            const auto held = running_at(*design, corner);
            const S    nominal =
                sections_delay(held.data(), held.size(),
                               response_terms_of(response_point_of(reference_of(spec.with_frequency(corner)))));
            const float apart = std::fabs(static_cast<float>(nominal) - design->latency().nominal);
            need              = std::fmax(need, apart + deviation_by_rule(held, nominal, everywhere));
        }
        std::printf("%s, response %u, %zu sections over %g to %g: a deviation of %.9g, the words that run need %.9g\n",
                    sizeof(S) == sizeof(float) ? "float" : "double", static_cast<unsigned>(spec.response), Sections,
                    static_cast<double>(lowest), static_cast<double>(highest),
                    static_cast<double>(design->latency().deviation), static_cast<double>(need));
        EXPECT_EQ(bits_of(design->latency().deviation), bits_of(need));
    }

    // What a floating controlled design states of its range is read from the words its stage runs,
    // the fit's `g` and what it derives, and not from the designer's tangent: at 0.4999 of the rate
    // a last bit of `g` moves a float bell's deviation by a tenth.
    // @relation(CAT-SVF-CONTROLLED-DESIGN-006, scope=function)
    TYPED_TEST(response_readers, AControlledDesignsDeviationCoversTheWordsItsStageRuns) {
        using real = TypeParam;
        const catenae::svf_spec<real> at{};
        covers_what_runs<real, 1>(at.with_response(svf_response::bell)
                                      .with_frequency(static_cast<real>(0.444283605))
                                      .with_q(static_cast<real>(99.5784225))
                                      .with_gain_db(real{-24}),
                                  static_cast<real>(0.108614348), static_cast<real>(0.4999));
        covers_what_runs<real, 1>(
            at.with_response(svf_response::lowpass).with_frequency(static_cast<real>(0.001)).with_q(real{10}),
            static_cast<real>(0.001), static_cast<real>(0.1));
        covers_what_runs<real, 1>(at.with_response(svf_response::morph)
                                      .with_frequency(static_cast<real>(0.1))
                                      .with_position(static_cast<real>(0.3)),
                                  static_cast<real>(0.01), static_cast<real>(0.45));
        covers_what_runs<real, 4>(at.with_response(svf_response::bandpass)
                                      .with_frequency(static_cast<real>(0.4999))
                                      .with_resonance(static_cast<real>(0.3)),
                                  static_cast<real>(0.32), static_cast<real>(0.4999));
    }

    // The nominal a controlled design states is the designed filter's, whose `g` is the designer's
    // tangent; the filter that runs at rest has the fit's. Near Nyquist a last bit between the two
    // is percents of a float band-pass's delay.
    // @relation(CAT-SVF-CONTROLLED-DESIGN-007, scope=function)
    TYPED_TEST(response_readers, AControlledNominalIsTheDesignedFiltersAndNotTheFits) {
        using real      = TypeParam;
        const real rest = static_cast<real>(0.4999);
        float      most = 0.0f;
        for (int step = 0; step <= 20; ++step) {
            const auto design = catenae::svf_controlled_design<real, 4>::from_spec(
                catenae::svf_spec<real>{}
                    .with_response(svf_response::bandpass)
                    .with_frequency(rest)
                    .with_resonance(static_cast<real>(step) * static_cast<real>(0.05)),
                catenae::svf_control_range<real>{static_cast<real>(0.4), rest});
            ASSERT_TRUE(design.has_value());
            const auto  held = running_at(*design, rest);
            const float runs = static_cast<float>(
                sections_delay(held.data(), held.size(), response_terms_of(response_point_of(rest))));
            most = std::fmax(most, std::fabs(design->latency().nominal - runs) / runs);
        }
        std::printf("%s: band-passes of four sections at rest at 0.4999: the nominal is that of the words that run "
                    "within %.3g of it\n",
                    sizeof(real) == sizeof(float) ? "float" : "double", static_cast<double>(most));
        EXPECT_LE(most, sizeof(real) == sizeof(float) ? 0.026f : 1e-5f);
#if defined(__x86_64__) && defined(__GLIBC__)
        // The requirement's figure, where it was measured: a `tanf` that rounds otherwise moves it.
        EXPECT_NEAR(most, sizeof(real) == sizeof(float) ? 0.0172f : 0.0f, 5e-5f);
#endif
    }

    /// The transfer function of a state-variable section's words, read in double with the
    /// numerator's middle term as the words leave it.
    template <typename S>
    s_section<double> section_as_it_rounds(const catenae::svf_design<S, 1>& design) {
        constexpr double q26  = k_is_fixed<S> ? 1.490116119384765625e-8 : 1.0;
        constexpr double q30  = k_is_fixed<S> ? 9.31322574615478515625e-10 : 1.0;
        const auto&      row  = design.rows()[0];
        const double     g    = static_cast<double>(row[0]) * q26;
        const double     m0   = static_cast<double>(row[2]) * q26;
        const double     m1   = static_cast<double>(row[3]) * q26;
        const double     m2   = static_cast<double>(row[4]) * q26;
        const double     a1   = static_cast<double>(design.derived()[0][0]) * q30;
        const double     a2   = static_cast<double>(design.derived()[0][1]) * q30;
        const double     half = catenae::detail::svf_half_damping(g, a1, a2);
        return {{(m0 + m2) * (g * a2), m0 * half + m1 * a2, m0 * a1}, {g * a2, half, a1}};
    }

    /// How far a design's stated latency is from its words' own with the middle term left in: the
    /// nominal, and the deviation by the scan's rule about the words' nominal, each of itself.
    struct departures {
        double nominal   = 0.0;
        double deviation = 0.0;
        int    made      = 0;
    };

    template <typename S>
    void from_its_words(svf_response response, double frequency, double q, departures& most) {
        using real        = typename catenae::svf_spec<S>::real;
        const auto design = catenae::svf_design<S, 1>::from_spec(catenae::svf_spec<S>{}
                                                                     .with_response(response)
                                                                     .with_frequency(static_cast<real>(frequency))
                                                                     .with_q(static_cast<real>(q)));
        if (!design.has_value()) {
            return; // a resonance fixed point's count refuses
        }
        ++most.made;
        const std::vector<s_section<double>> words     = {section_as_it_rounds(*design)};
        const double                         reference = response == svf_response::highpass ? 0.5 : 0.0;
        const double own    = section_delay(words[0], response_terms_of(response_point_of(reference)));
        const auto   all    = static_cast<double>(deviation_by_rule(words, own, false));
        const auto   stated = design->latency();
        most.nominal        = std::fmax(most.nominal,
                                        std::fabs(static_cast<double>(stated.nominal) - own) / std::fmax(1.0, std::fabs(own)));
        most.deviation =
            std::fmax(most.deviation, std::fabs(static_cast<double>(stated.deviation) - all) / std::fmax(1.0, all));
    }

    /// How many hundredths of a corner apart the corners below are, of the eight in all: fewer
    /// under an emulator, whose time a design and the rule's reading of it take.
    constexpr int k_corner_step =
#if defined(CATENAE_TEST_EMULATED)
        4;
#else
        1;
#endif

    /// Eight corners from `corner`, a hundredth of it apart, or as far below Nyquist, of a
    /// high-pass, a notch and a peak.
    template <typename S>
    departures near_a_corner(double corner, bool below_nyquist) {
        departures most;
        for (const svf_response response : {svf_response::highpass, svf_response::notch, svf_response::peak}) {
            for (int step = 0; step < 8; step += k_corner_step) {
                const double at = corner * (1.0 + 0.01 * step);
                for (const double q : {0.1, 0.7071067811865476, 2.0, 10.0, 50.0, 100.0}) {
                    from_its_words<S>(response, below_nyquist ? 0.5 - at : at, q, most);
                }
            }
        }
        return most;
    }

    // A high-pass, a notch and a peak are read with no middle term in their numerator, as their row
    // has none, where the roundings of `a1` and `a2` leave the running filter a little: what a float
    // design states is off its words' by what that is, percents at the lowest corners and the
    // highest. A double design's is not, within the float its latency is stated in.
    // @relation(CAT-RESPONSE-KERNEL-007, scope=function)
    TEST(response_kernel, AHighpassANotchAndAPeakAreReadWithNoMiddleTerm) {
        struct figures {
            double corner;
            bool   below_nyquist;
            double nominal;   ///< the requirement's figures, of a float design
            double deviation; ///<
        };
        for (const figures& f : {figures{1e-4, false, 0.0180, 0.0349}, figures{1e-3, false, 1.45e-3, 2.94e-3},
                                 figures{1e-2, false, 3.68e-5, 4.61e-4}, figures{1e-2, true, 5.16e-5, 4.57e-4},
                                 figures{1e-3, true, 2.94e-3, 5.96e-3}, figures{1.001e-4, true, 1.32e-2, 2.70e-2}}) {
            const departures in_float  = near_a_corner<float>(f.corner, f.below_nyquist);
            const departures in_double = near_a_corner<double>(f.corner, f.below_nyquist);
            std::printf("high-passes, notches and peaks from %g of the rate %s: of their words' own nominal and "
                        "deviation, %d in float are within %.3g and %.3g, %d in double within %.2g and %.2g\n",
                        f.corner, f.below_nyquist ? "below Nyquist" : "up", in_float.made, in_float.nominal,
                        in_float.deviation, in_double.made, in_double.nominal, in_double.deviation);
            EXPECT_EQ(in_float.made, 144 / k_corner_step);
            EXPECT_EQ(in_double.made, 144 / k_corner_step);
            EXPECT_LE(in_float.nominal, 1.5 * f.nominal) << f.corner;
            EXPECT_LE(in_float.deviation, 1.5 * f.deviation) << f.corner;
            EXPECT_LE(in_double.nominal, 1e-7) << f.corner;
            EXPECT_LE(in_double.deviation, 1e-7) << f.corner;
#if defined(__x86_64__) && defined(__GLIBC__)
            // The requirement's figures, to their last digit where they were measured: a `tanf` that
            // rounds otherwise moves them.
            EXPECT_NEAR(in_float.nominal, f.nominal, 0.005 * f.nominal) << f.corner;
            EXPECT_NEAR(in_float.deviation, f.deviation, 0.005 * f.deviation) << f.corner;
#endif
        }
#if !defined(CATENAE_TEST_EMULATED)
        // q31's `a1` and `a2` have more bits at a low corner than float's. Its designer counts over
        // the frames of its tail, which under an emulator is minutes here.
        const departures in_q31 = near_a_corner<catenae::q31>(1e-3, false);
        std::printf("the same in q31 from 0.001 of the rate up, %d designs: within %.3g and %.3g\n", in_q31.made,
                    in_q31.nominal, in_q31.deviation);
        EXPECT_GT(in_q31.made, 100);
        EXPECT_LE(in_q31.nominal, 6e-5);
        EXPECT_LE(in_q31.deviation, 6e-5);
#endif
    }


    /// The sum of the magnitudes of the impulse response of (c0 + c1 z^-1 + c2 z^-2) over
    /// (1 + a1 z^-1 + a2 z^-2), by running it for `frames` frames.
    wide impulse_sum(wide c0, wide c1, wide c2, wide a1, wide a2, std::size_t frames) {
        wide sum = 0.0L;
        wide s1  = 0.0L;
        wide s2  = 0.0L;
        for (std::size_t n = 0; n < frames; ++n) {
            const wide x = n == 0 ? 1.0L : 0.0L;
            const wide y = c0 * x + s1;
            s1           = c1 * x - a1 * y + s2;
            s2           = c2 * x - a2 * y;
            sum += std::fabs(y);
        }
        return sum;
    }

    /// The bound's recursion over the sums themselves: what the library's bound is no less than.
    template <typename S, std::size_t K>
    wide sums_of(const catenae::biquad_design<S, K>& design, std::size_t frames) {
        wide bound = 0.0L;
        for (std::size_t s = 0; s < K; ++s) {
            const auto& c  = design.table()[s];
            const wide  a1 = static_cast<wide>(c[3]);
            const wide  a2 = static_cast<wide>(c[4]);
            bound          = bound
                        * impulse_sum(static_cast<wide>(c[0]), static_cast<wide>(c[1]), static_cast<wide>(c[2]), a1, a2,
                                      frames)
                    + 9.0L * impulse_sum(1.0L, 0.0L, 0.0L, a1, a2, frames);
        }
        return bound;
    }

    /// A floating design's rows, each the double it is exactly.
    template <typename S, std::size_t K>
    std::array<biquad_row<double>, K> rows_of(const catenae::biquad_design<S, K>& design) {
        std::array<biquad_row<double>, K> rows{};
        for (std::size_t s = 0; s < K; ++s) {
            for (std::size_t i = 0; i < 5; ++i) {
                rows[s][i] = static_cast<double>(design.table()[s][i]);
            }
        }
        return rows;
    }

    /// What a floating design of that bound states: the larger of it and 256, times the format's
    /// smallest normal value, as a float.
    template <typename S>
    float stated_residue(double bound) {
        const double least = static_cast<double>(std::numeric_limits<S>::min());
        const auto   f     = static_cast<float>((bound > 256.0 ? bound : 256.0) * least);
        return f > 0.0f ? f : std::numeric_limits<float>::denorm_min();
    }

    struct residues {
        int    made   = 0;
        int    differ = 0;   ///< whose residue is not the larger of 256 and the rows' bound
        int    above  = 0;   ///< whose bound is above 256
        int    under  = 0;   ///< whose bound is under the sums it bounds
        double most   = 0.0; ///< the bound over the sums, at most
    };

    /// One design against the rule and against the sums. The sums are run for 40,000 frames,
    /// which is all of each to a part in 1e12 where the poles are within 0.999 of the origin.
    template <typename S, std::size_t K>
    void residue_of(const catenae::biquad_design<S, K>& design, residues& seen) {
        const auto   rows  = rows_of(design);
        const double bound = catenae::detail::held_residue_bound(span<const biquad_row<double>>(rows));
        const wide   sums  = sums_of(design, 40000);
        ++seen.made;
        seen.differ += bits_of(design.flush_residue()) != bits_of(stated_residue<S>(bound));
        seen.above += bound > 256.0;
        seen.under += static_cast<wide>(bound) < sums * (1.0L - 1e-9L);
        const double over = static_cast<double>(static_cast<wide>(bound) / sums);
        seen.most         = over > seen.most ? over : seen.most;
    }

    template <typename T>
    class held_residue_formats : public ::testing::Test {};

    using floating_formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(held_residue_formats, floating_formats, );

    // @relation(CAT-BIQUAD-DESIGN-015, scope=function)
    TYPED_TEST(held_residue_formats, AFloatingDesignsResidueIsTheLargerOf256AndItsRowsBound) {
        using sample = TypeParam;
        residues seen;
        for (unsigned response = 0; response < 9; ++response) {
            for (const double frequency : {0.02, 0.1, 0.25, 0.45}) {
                for (const double q : {0.3, 0.7071067811865476, 6.0}) {
                    const biquad_spec spec{static_cast<biquad_response>(response), frequency, q, -9.0};
                    const auto        one = catenae::biquad_design<sample, 1>::from_spec(spec);
                    if (one.has_value()) {
                        residue_of(*one, seen);
                    }
                }
            }
        }
        for (const double cutoff : {0.02, 0.1, 0.25, 0.45}) {
            const auto four  = catenae::butterworth_design<sample, 4>::from_spec(catenae::butterworth_spec{cutoff});
            const auto eight = catenae::butterworth_design<sample, 8>::from_spec(catenae::butterworth_spec{cutoff});
            ASSERT_TRUE(four.has_value() && eight.has_value()) << cutoff;
            residue_of(*four, seen);
            residue_of(*eight, seen);
        }
        const auto weighting = catenae::k_weighting_design<sample>::from_spec(catenae::loudness_spec{48000.0});
        ASSERT_TRUE(weighting.has_value());
        residue_of(*weighting, seen);
        std::printf("%s: %d designs, %d whose residue is not the rule's, %d whose bound is above 256, %d whose bound "
                    "is under its sums; a bound is at most %.3f times its sums\n",
                    sizeof(sample) == 4 ? "float" : "double", seen.made, seen.differ, seen.above, seen.under,
                    seen.most);
        EXPECT_GT(seen.made, 100);
        EXPECT_EQ(seen.differ, 0);
        EXPECT_EQ(seen.under, 0);
        // Both sides of the rule are met: designs whose bound is the larger, and whose is not.
        EXPECT_GT(seen.above, 0);
        EXPECT_LT(seen.above, seen.made);
    }

} // namespace
