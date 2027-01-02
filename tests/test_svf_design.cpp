/// @file test_svf_design.cpp
/// @brief svf_design's contract (include/catenae/svf_design.h): its rows, what it refuses, the
/// damping of its words, its latency and its tails.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/biquad_design.h"
#include "catenae/check.h"
#include "catenae/svf.h"
#include "catenae/svf_design.h"
#include "catenae_test/analysis.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/floating_point.h"
#include "catenae_test/harness.h"
#include "filter_sweep.h"
#include "stated_bound_support.h"
#include "svf_reference.h"

namespace {

    using catenae::status;
    using catenae::svf_response;
    using svf_reference::butter;
    using svf_reference::is;
    using svf_reference::made;
    using svf_reference::pi;
    using svf_reference::row;
    using svf_reference::spec;

    template <typename T>
    class svf_design_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(svf_design_formats, formats, );

    template <typename S>
    constexpr bool is_double = std::is_same<S, double>::value;

    /// Whether a float figure that rests on how a low corner's words round is held to its last
    /// digit: on x86-64 with glibc, where the requirements' were measured. A `tanf` one unit in its
    /// last place away rounds them otherwise, so elsewhere each is held to a wider bound.
    constexpr bool quoted_to_the_digit =
#if defined(__x86_64__) && defined(__GLIBC__)
        true;
#else
        false;
#endif

    template <typename S>
    catenae::svf_design<S, 1> made1(const catenae::svf_spec<S>& s) {
        return made<S, 1>(s);
    }

    template <typename S>
    catenae::svf_design<S, 2> made2(const catenae::svf_spec<S>& s) {
        return made<S, 2>(s);
    }

    template <typename S>
    catenae::svf_design<S, 3> made3(const catenae::svf_spec<S>& s) {
        return made<S, 3>(s);
    }

    template <typename S>
    catenae::svf_design<S, 4> made4(const catenae::svf_spec<S>& s) {
        return made<S, 4>(s);
    }

    /// |a - b| as a part of |b|, or of 1 where b is small.
    double relative(double a, double b) {
        return std::fabs(a - b) / std::max(std::fabs(b), 1.0);
    }

    template <typename A, typename B>
    bool same_bytes(const A& a, const B& b) {
        return sizeof(A) == sizeof(B) && std::memcmp(&a, &b, sizeof(A)) == 0;
    }

    /// The largest difference between a mono stage's output and a reference's, over `in`.
    template <typename S, std::size_t Sections>
    double worst_against(const catenae::svf_design<S, Sections>& d, const std::vector<double>& in,
                         const std::vector<double>& reference) {
        using stage_t = catenae::svf<S, 1, Sections>;
        const stage_t           stage(d);
        typename stage_t::state st{};
        catenae::no_workspace   ws{};
        stage.reset(st);
        std::vector<S> x(in.size());
        for (std::size_t n = 0; n < in.size(); ++n) {
            x[n] = static_cast<S>(in[n]);
        }
        std::vector<S> y(in.size());
        static_cast<void>(stage.run(st, ws, catenae::span<const S>(x), catenae::span<S>(y)));
        double worst = 0.0;
        for (std::size_t n = 0; n < in.size(); ++n) {
            worst = std::max(worst, std::fabs(static_cast<double>(y[n]) - reference[n]));
        }
        return worst;
    }

    /// A mono stage's output over `in`, as doubles.
    template <typename S, std::size_t Sections>
    std::vector<double> through(const catenae::svf_design<S, Sections>& d, const std::vector<double>& in) {
        using stage_t = catenae::svf<S, 1, Sections>;
        const stage_t           stage(d);
        typename stage_t::state st{};
        catenae::no_workspace   ws{};
        stage.reset(st);
        std::vector<S> x(in.size());
        for (std::size_t n = 0; n < in.size(); ++n) {
            x[n] = static_cast<S>(in[n]);
        }
        static_cast<void>(stage.run(st, ws, catenae::span<const S>(x), catenae::span<S>(x)));
        return std::vector<double>(x.begin(), x.end());
    }

    std::vector<double> noise(std::size_t frames, std::uint32_t seed) {
        catenae_test::signal s(seed);
        std::vector<double>  v(frames);
        for (double& x : v) {
            x = 0.5 * static_cast<double>(s.next<float>());
        }
        return v;
    }

    // Each response at one section is its row by the card's table, and the stage that runs it
    // is that row's transfer function: its impulse response is the biquad's of the same row.
    //
    // @relation(CAT-SVF-DESIGN-001, scope=function)
    TYPED_TEST(svf_design_formats, EachResponseAtOneSectionIsItsRow) {
        using sample = TypeParam;
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<double> frequencies = {0.01, 0.3};
        const std::vector<double> qs          = {butter, 4.0};
        constexpr std::size_t     frames      = 128;
#else
        const std::vector<double> frequencies = {0.001, 0.01, 0.1, 0.3, 0.45};
        const std::vector<double> qs          = {0.5, butter, 4.0};
        constexpr std::size_t     frames      = 512;
#endif
        std::vector<double> impulse(frames, 0.0);
        impulse[0]          = 1.0;
        double worst_row    = 0.0;
        double worst_output = 0.0;
        for (const svf_response r : svf_reference::every_response) {
            for (const double f : frequencies) {
                for (const double q : qs) {
                    for (const double gain : {-9.0, 9.0}) {
                        if (gain < 0.0 && !svf_reference::reads_gain(r)) {
                            continue;
                        }
                        const catenae::svf_spec<sample> s = spec<sample>(r, f, q, gain, 0.3);
                        const auto                      d = made<sample>(s);
                        // Of the numbers the spec holds: a float's frequency is not the double's.
                        const row want =
                            svf_reference::row_of(r, static_cast<double>(s.frequency), static_cast<double>(s.q),
                                                  static_cast<double>(s.gain_db), static_cast<double>(s.position));
                        const row    got = svf_reference::as_row(d.rows()[0]);
                        const double e =
                            std::max({relative(got.g, want.g) / std::max(1.0 / want.g, 1.0), relative(got.k, want.k),
                                      relative(got.m0, want.m0), relative(got.m1, want.m1), relative(got.m2, want.m2)});
                        worst_row = std::max(worst_row, e);
                        const std::vector<double> reference =
                            svf_reference::direct_form(svf_reference::biquad_of(got), impulse);
                        double peak = 0.0;
                        for (const double v : reference) {
                            peak = std::max(peak, std::fabs(v));
                        }
                        worst_output = std::max(worst_output, worst_against(d, impulse, reference) / peak);
                    }
                }
            }
        }
        std::printf(
            "%s: a row is its table's within %.2e; an impulse response is its biquad's within %.2e of its peak\n",
            is_double<sample> ? "double" : "float", worst_row, worst_output);
        // Measured on the hosted Linux leg (GCC 13, glibc): 8.7e-16 and 3.4e-12 in double, 8.5e-8
        // and 1.6e-5 in float. Another maths library rounds tan otherwise, so each bound has room.
        EXPECT_LE(worst_row, is_double<sample> ? 4e-15 : 2e-6);
        EXPECT_LE(worst_output, is_double<sample> ? 1e-8 : 5e-4);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figures, each to its last digit.
        EXPECT_NEAR(worst_row, is_double<sample> ? 8.7e-16 : 8.5e-8, is_double<sample> ? 0.05e-16 : 0.05e-8);
        EXPECT_NEAR(worst_output, is_double<sample> ? 3.4e-12 : 1.6e-5, is_double<sample> ? 0.05e-12 : 0.05e-5);
#endif
    }

    catenae::biquad_response cookbook_of(svf_response r) {
        switch (r) {
        case svf_response::lowpass:
            return catenae::biquad_response::lowpass;
        case svf_response::highpass:
            return catenae::biquad_response::highpass;
        case svf_response::bandpass:
            return catenae::biquad_response::bandpass_skirt;
        case svf_response::notch:
            return catenae::biquad_response::notch;
        case svf_response::allpass:
            return catenae::biquad_response::allpass;
        case svf_response::bell:
            return catenae::biquad_response::peaking;
        case svf_response::low_shelf:
            return catenae::biquad_response::low_shelf;
        case svf_response::high_shelf:
        case svf_response::peak:
        case svf_response::morph:
            break;
        }
        return catenae::biquad_response::high_shelf;
    }

    constexpr std::array<svf_response, 8> the_cookbooks = {
        svf_response::lowpass, svf_response::highpass, svf_response::bandpass,  svf_response::notch,
        svf_response::allpass, svf_response::bell,     svf_response::low_shelf, svf_response::high_shelf};

    // The eight responses the cookbook has are the cookbook's: the row as a biquad is
    // `biquad_design`'s five coefficients at the same frequency, Q and gain.
    //
    // @relation(CAT-SVF-DESIGN-002, scope=function)
    TEST(svf_design, TheCookbooksEightAreItsCoefficients) {
        double worst = 0.0;
        for (const svf_response r : the_cookbooks) {
            for (const double f : {0.01, 0.1, 0.3}) {
                for (const double q : {0.5, butter, 4.0}) {
                    for (const double gain : {-12.0, 12.0}) {
                        const auto d = made<double>(spec<double>(r, f, q, gain));
                        const auto b = catenae::biquad_design<double>::from_spec({cookbook_of(r), f, q, gain});
                        ASSERT_TRUE(b.has_value());
                        const std::array<double, 5> mine = svf_reference::biquad_of(svf_reference::as_row(d.rows()[0]));
                        for (std::size_t j = 0; j < 5; ++j) {
                            worst = std::max(worst, relative(mine[j], b->table()[0][j]));
                        }
                    }
                }
            }
        }
        std::printf("the cookbook's eight: a row as a biquad is biquad_design's within %.2e\n", worst);
        EXPECT_LE(worst, 1e-12);
        // Not held to a digit: at double's rounding the hosts differ by their maths libraries,
        // 5.3e-16 under Linux GCC and 5.8e-16 under AppleClang.
    }

    /// Lowers `worst` to the SNR in dB, on `in`, of the svf of a cookbook design against the
    /// biquad of the same design.
    template <typename S>
    void lower_to_snr_against_biquad(svf_response r, double f, double q, double gain, const std::vector<double>& in,
                                     double& worst) {
        const auto d = made<S>(spec<S>(r, f, q, gain));
        const auto b = catenae::biquad_design<S>::from_spec({cookbook_of(r), f, q, gain});
        ASSERT_TRUE(b.has_value());
        const std::vector<double>                mine = through(d, in);
        const catenae::biquad<S, 1, 1>           stage(*b);
        typename catenae::biquad<S, 1, 1>::state st{};
        catenae::no_workspace                    ws{};
        std::vector<S>                           x(in.size());
        for (std::size_t n = 0; n < in.size(); ++n) {
            x[n] = static_cast<S>(in[n]);
        }
        static_cast<void>(stage.run(st, ws, catenae::span<const S>(x), catenae::span<S>(x)));
        double signal = 0.0;
        double error  = 0.0;
        for (std::size_t n = 0; n < in.size(); ++n) {
            const double e = mine[n] - static_cast<double>(x[n]);
            signal += mine[n] * mine[n];
            error += e * e;
        }
        const double snr = error > 0.0 ? 10.0 * std::log10(signal / error) : 400.0;
        worst            = std::min(worst, snr);
    }

    // `svf` and `biquad` of one cookbook design agree on noise.
    //
    // @relation(CAT-SVF-DESIGN-003, scope=function)
    TYPED_TEST(svf_design_formats, OnNoiseItIsTheBiquadOfTheSameDesign) {
        using sample = TypeParam;
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<double> frequencies = {0.1};
        const std::vector<double> qs          = {butter};
        constexpr std::size_t     frames      = 1024;
#else
        const std::vector<double> frequencies = {0.01, 0.1, 0.3};
        const std::vector<double> qs          = {0.5, butter, 4.0};
        constexpr std::size_t     frames      = 16384;
#endif
        const std::vector<double> in    = noise(frames, 5);
        double                    worst = std::numeric_limits<double>::infinity();
        for (const svf_response r : the_cookbooks) {
            for (const double f : frequencies) {
                for (const double q : qs) {
                    for (const double gain : {-12.0, 12.0}) {
                        if (gain < 0.0 && !svf_reference::reads_gain(r)) {
                            continue;
                        }
                        lower_to_snr_against_biquad<sample>(r, f, q, gain, in, worst);
                    }
                }
            }
        }
        std::printf(
            "%s: svf and biquad of one cookbook design on noise, the least SNR of one against the other %.1f dB\n",
            is_double<sample> ? "double" : "float", worst);
        // Measured on the hosted Linux leg: 259.1 dB in double, 91.1 dB in float, where a float
        // biquad's coefficients at 0.01 of the rate are the looser side.
        EXPECT_GE(worst, is_double<sample> ? 220.0 : 70.0);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figure in float, to its last digit. Double's is not held to one: it
        // is the two stages' rounding, 259.1 dB under Linux GCC and 259.2 dB under AppleClang.
        if (!is_double<sample>) {
            EXPECT_NEAR(worst, 91.1, 0.05);
        }
#endif
    }

    /// The gain in dB of a design at `f`, by a sine through its stage and a least-squares fit.
    template <typename S, std::size_t Sections>
    double measured_gain_db(const catenae::svf_design<S, Sections>& d, double f) {
        constexpr std::size_t settle = 6000;
        constexpr std::size_t fitted = 2000;
        std::vector<double>   in(settle + fitted);
        for (std::size_t n = 0; n < in.size(); ++n) {
            in[n] = 0.5 * std::sin(2.0 * pi * f * static_cast<double>(n));
        }
        const std::vector<double> out = through(d, in);
        const std::vector<double> tail(out.begin() + static_cast<std::ptrdiff_t>(settle), out.end());
        return 20.0 * std::log10(catenae_test::analysis::fit_sine(tail, f).amplitude / 0.5);
    }

    // A low-pass and a high-pass at resonance 0 are the Butterworth: half power at the cutoff.
    //
    // @relation(CAT-SVF-DESIGN-004, scope=function)
    TYPED_TEST(svf_design_formats, AButterworthIsHalfPowerAtItsCutoff) {
        using sample               = TypeParam;
        constexpr double half_db   = -3.010299956639812;
        const double     tolerance = is_double<sample> ? 1e-6 : 2e-4;
        for (const svf_response r : {svf_response::lowpass, svf_response::highpass}) {
            for (const double f : {0.05, 0.2}) {
                const double one   = measured_gain_db(made1<sample>(spec<sample>(r, f, butter)), f);
                const double two   = measured_gain_db(made2<sample>(spec<sample>(r, f)), f);
                const double three = measured_gain_db(made3<sample>(spec<sample>(r, f)), f);
                const double four  = measured_gain_db(made4<sample>(spec<sample>(r, f)), f);
                EXPECT_NEAR(one, half_db, tolerance) << svf_reference::name_of(r) << " at " << f;
                EXPECT_NEAR(two, half_db, tolerance) << svf_reference::name_of(r) << " at " << f;
                EXPECT_NEAR(three, half_db, tolerance) << svf_reference::name_of(r) << " at " << f;
                EXPECT_NEAR(four, half_db, tolerance) << svf_reference::name_of(r) << " at " << f;
            }
        }
    }

    template <typename S, std::size_t Sections>
    void sections_are_spread(svf_response r, double resonance) {
        const auto             d         = made<S, Sections>(spec<S>(r, 0.07, 3.0, 0.0, 0.0, resonance));
        const double           tolerance = is_double<S> ? 1e-15 : 2e-7;
        const std::vector<row> rows      = svf_reference::rows_of(d);
        for (std::size_t i = 0; i < Sections; ++i) {
            const double q = Sections == 2
                                 ? svf_reference::q_of_two[i]
                                 : (Sections == 3 ? svf_reference::q_of_three[i] : svf_reference::q_of_four[i]);
            double       k = 1.0 / q;
            if (i + 1 == Sections) {
                k = std::max(k * (1.0 - resonance), 0.01);
            }
            EXPECT_LE(relative(rows[i].k, k), tolerance) << "section " << i << " at resonance " << resonance;
            EXPECT_EQ(d.rows()[i][0], d.rows()[0][0]) << "the sections of one design share g";
            const std::array<double, 3> m = svf_reference::mixes_of(r, rows[i].k);
            EXPECT_LE(relative(rows[i].m0, m[0]), tolerance);
            EXPECT_LE(relative(rows[i].m1, m[1]), tolerance);
            EXPECT_LE(relative(rows[i].m2, m[2]), tolerance);
        }
    }

    // A cascade's sections take the Butterworth Qs in order, sharpest last, each with the
    // response's mixes for its own k; the last section's k is by the resonance and its floor.
    //
    // @relation(CAT-SVF-DESIGN-005, scope=function)
    TYPED_TEST(svf_design_formats, ACascadesSectionsAreTheButterworthQs) {
        for (const svf_response r : {svf_response::lowpass, svf_response::highpass, svf_response::notch,
                                     svf_response::allpass, svf_response::peak}) {
            for (const double resonance : {0.0, 0.25, 0.9, 1.0}) {
                sections_are_spread<TypeParam, 2>(r, resonance);
                sections_are_spread<TypeParam, 3>(r, resonance);
                sections_are_spread<TypeParam, 4>(r, resonance);
            }
        }
        // At resonance 1 the last k is the floor itself, as the type holds it.
        using word = typename catenae::svf_design<TypeParam, 4>::word_type;
        EXPECT_EQ(made4<TypeParam>(spec<TypeParam>(svf_response::lowpass, 0.07, 1.0, 0.0, 0.0, 1.0)).rows()[3][1],
                  static_cast<word>(0.01));
    }

    /// The largest gain of a cascade in dB over a fine grid about its corner, and at its corner.
    struct levels {
        double largest_db;
        double at_corner_db;
    };

    levels levels_of(const std::vector<row>& rows) {
        double largest = -400.0;
        for (int i = -4000; i <= 4000; ++i) {
            const double x = std::pow(2.0, static_cast<double>(i) / 1000.0);
            double       p = 1.0;
            for (const row& r : rows) {
                p *= svf_reference::power_gain(r, x);
            }
            largest = std::max(largest, 10.0 * std::log10(p));
        }
        double corner = 1.0;
        for (const row& r : rows) {
            corner *= svf_reference::power_gain(r, 1.0);
        }
        return {largest, 10.0 * std::log10(corner)};
    }

    // What a cascade of the other responses is: a limit the card states in these figures.
    //
    // @relation(CAT-SVF-DESIGN-006, scope=function)
    TEST(svf_design, ACascadeOfTheOtherResponsesIsWhatItsCardSays) {
        const auto rows2 = [](svf_response r, double resonance) {
            return svf_reference::rows_of(made2<double>(spec<double>(r, 0.01, 1.0, 0.0, 0.0, resonance)));
        };
        const auto rows3 = [](svf_response r, double resonance) {
            return svf_reference::rows_of(made3<double>(spec<double>(r, 0.01, 1.0, 0.0, 0.0, resonance)));
        };
        const auto rows4 = [](svf_response r, double resonance) {
            return svf_reference::rows_of(made4<double>(spec<double>(r, 0.01, 1.0, 0.0, 0.0, resonance)));
        };
        // A band-pass is the product of its sections, not a Butterworth band-pass.
        EXPECT_NEAR(levels_of(rows2(svf_response::bandpass, 0.0)).largest_db, -3.0103, 0.001);
        EXPECT_NEAR(levels_of(rows2(svf_response::bandpass, 0.0)).at_corner_db, -3.0103, 0.001);
        EXPECT_NEAR(levels_of(rows3(svf_response::bandpass, 0.0)).largest_db, -3.0103, 0.001);
        EXPECT_NEAR(levels_of(rows4(svf_response::bandpass, 0.0)).largest_db, -3.0103, 0.001);
        // A peak's sections multiply.
        EXPECT_NEAR(levels_of(rows2(svf_response::peak, 0.0)).at_corner_db, 9.0, 0.05);
        EXPECT_NEAR(levels_of(rows3(svf_response::peak, 0.0)).at_corner_db, 15.1, 0.05);
        EXPECT_NEAR(levels_of(rows4(svf_response::peak, 0.0)).at_corner_db, 21.1, 0.05);
        EXPECT_NEAR(levels_of(rows2(svf_response::peak, 1.0)).at_corner_db, 46.7, 0.05);
        EXPECT_NEAR(levels_of(rows3(svf_response::peak, 1.0)).at_corner_db, 49.3, 0.05);
        EXPECT_NEAR(levels_of(rows4(svf_response::peak, 1.0)).at_corner_db, 52.9, 0.05);
        // A low-pass toward resonance 1 has the last section's peak, a Q of 100.
        EXPECT_NEAR(levels_of(rows2(svf_response::lowpass, 1.0)).largest_db, 34.7, 0.05);
        EXPECT_NEAR(levels_of(rows3(svf_response::lowpass, 1.0)).largest_db, 31.3, 0.05);
        EXPECT_NEAR(levels_of(rows4(svf_response::lowpass, 1.0)).largest_db, 28.8, 0.05);
        // A notch and an all-pass are unity away from the corner at every resonance.
        for (const double resonance : {0.0, 1.0}) {
            EXPECT_NEAR(svf_reference::gain_db(rows4(svf_response::notch, resonance), 0.0001), 0.0, 0.01);
            EXPECT_NEAR(svf_reference::gain_db(rows4(svf_response::notch, resonance), 0.4), 0.0, 0.01);
            EXPECT_NEAR(levels_of(rows4(svf_response::allpass, resonance)).largest_db, 0.0, 1e-9);
        }
        // Past the floor on k a larger resonance changes nothing: above 0.98693 at two sections
        // and 0.97437 at four.
        EXPECT_TRUE(same_bytes(made2<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 0.987)).rows(),
                               made2<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 1.0)).rows()));
        EXPECT_FALSE(same_bytes(made2<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 0.9868)).rows(),
                                made2<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 1.0)).rows()));
        EXPECT_TRUE(same_bytes(made3<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 0.980685)).rows(),
                               made3<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 1.0)).rows()));
        EXPECT_FALSE(
            same_bytes(made3<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 0.980675)).rows(),
                       made3<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 1.0)).rows()));
        EXPECT_TRUE(same_bytes(made4<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 0.9745)).rows(),
                               made4<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 1.0)).rows()));
        EXPECT_FALSE(same_bytes(made4<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 0.9743)).rows(),
                                made4<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 1.0)).rows()));
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's two resonances, each to its last digit: the same rows half a digit
        // above it, others half a digit below.
        EXPECT_TRUE(same_bytes(made2<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 0.986935)).rows(),
                               made2<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 1.0)).rows()));
        EXPECT_FALSE(
            same_bytes(made2<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 0.986925)).rows(),
                       made2<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 1.0)).rows()));
        EXPECT_TRUE(same_bytes(made4<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 0.974375)).rows(),
                               made4<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 1.0)).rows()));
        EXPECT_FALSE(
            same_bytes(made4<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 0.974365)).rows(),
                       made4<double>(spec<double>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 1.0)).rows()));
#endif
    }

    // The morph: at each stop the named response's mixes, between two their linear blend.
    //
    // @relation(CAT-SVF-DESIGN-007, scope=function)
    TYPED_TEST(svf_design_formats, TheMorphIsItsStopsAndTheirBlend) {
        using sample                                = TypeParam;
        constexpr std::array<svf_response, 5> stops = {svf_response::lowpass, svf_response::bandpass,
                                                       svf_response::highpass, svf_response::notch,
                                                       svf_response::lowpass};
        for (std::size_t i = 0; i < stops.size(); ++i) {
            const double position = 0.25 * static_cast<double>(i);
            const auto   morph    = made<sample>(spec<sample>(svf_response::morph, 0.05, 2.0, 0.0, position));
            const auto   named    = made<sample>(spec<sample>(stops[i], 0.05, 2.0));
            for (std::size_t j = 0; j < 5; ++j) {
                EXPECT_EQ(morph.rows()[0][j], named.rows()[0][j]) << "stop " << i << ", word " << j;
            }
        }
        const auto eighth = made<sample>(spec<sample>(svf_response::morph, 0.05, 2.0, 0.0, 0.125));
        EXPECT_EQ(eighth.rows()[0][2], sample{0});
        EXPECT_EQ(eighth.rows()[0][3], static_cast<sample>(0.5));
        EXPECT_EQ(eighth.rows()[0][4], static_cast<sample>(0.5));
        for (const double position : {0.05, 0.2, 0.31, 0.44, 0.6, 0.7, 0.85, 0.99}) {
            const catenae::svf_spec<sample> s         = spec<sample>(svf_response::morph, 0.05, 2.0, 0.0, position);
            const row                       got       = svf_reference::as_row(made<sample>(s).rows()[0]);
            const std::array<double, 3>     want      = svf_reference::morph_of(static_cast<double>(s.position), got.k);
            const double                    tolerance = is_double<sample> ? 1e-15 : 3e-7;
            EXPECT_NEAR(got.m0, want[0], tolerance) << position;
            EXPECT_NEAR(got.m1, want[1], tolerance) << position;
            EXPECT_NEAR(got.m2, want[2], tolerance) << position;
        }
        // Two to four sections: each section's blend, with its own k.
        const auto four = made4<sample>(spec<sample>(svf_response::morph, 0.05, 2.0, 0.0, 0.4));
        for (const row& r : svf_reference::rows_of(four)) {
            const std::array<double, 3> want = svf_reference::morph_of(
                static_cast<double>(static_cast<typename catenae::svf_spec<sample>::real>(0.4)), r.k);
            EXPECT_NEAR(r.m1, want[1], is_double<sample> ? 1e-15 : 3e-7);
        }
    }

    // Between two stops the morph's level falls: a limit, in these figures.
    //
    // @relation(CAT-SVF-DESIGN-008, scope=function)
    TEST(svf_design, BetweenTwoStopsTheMorphsLevelFalls) {
        for (const double position : {0.125, 0.375}) {
            const auto one   = made1<double>(spec<double>(svf_response::morph, 0.01, butter, 0.0, position));
            const auto two   = made2<double>(spec<double>(svf_response::morph, 0.01, butter, 0.0, position));
            const auto three = made3<double>(spec<double>(svf_response::morph, 0.01, butter, 0.0, position));
            const auto four  = made4<double>(spec<double>(svf_response::morph, 0.01, butter, 0.0, position));
            EXPECT_NEAR(levels_of(svf_reference::rows_of(one)).largest_db, -5.2, 0.05) << position;
            EXPECT_NEAR(levels_of(svf_reference::rows_of(two)).largest_db, -8.4, 0.05) << position;
            EXPECT_NEAR(levels_of(svf_reference::rows_of(three)).largest_db, -11.4, 0.05) << position;
            EXPECT_NEAR(levels_of(svf_reference::rows_of(four)).largest_db, -14.4, 0.05) << position;
        }
        // At a stop it does not: the low-pass's own level.
        EXPECT_NEAR(levels_of(svf_reference::rows_of(made<double>(spec<double>(svf_response::morph, 0.01)))).largest_db,
                    0.0, 0.001);
    }

    constexpr status made_it = static_cast<status>(0); // no status: the design was made

    /// The status from_spec() refuses a spec with, at 1 to 4 sections.
    template <typename S>
    status refused(std::size_t sections, const catenae::svf_spec<S>& s) {
        status found = made_it;
        if (sections == 1) {
            const auto d = catenae::svf_design<S, 1>::from_spec(s);
            found        = d.has_value() ? made_it : d.error();
        }
        else if (sections == 2) {
            const auto d = catenae::svf_design<S, 2>::from_spec(s);
            found        = d.has_value() ? made_it : d.error();
        }
        else if (sections == 3) {
            const auto d = catenae::svf_design<S, 3>::from_spec(s);
            found        = d.has_value() ? made_it : d.error();
        }
        else {
            const auto d = catenae::svf_design<S, 4>::from_spec(s);
            found        = d.has_value() ? made_it : d.error();
        }
        EXPECT_NE(found, made_it) << svf_reference::name_of(s.response) << " at " << static_cast<double>(s.frequency)
                                  << ", " << sections << " sections";
        return found;
    }

    /// Whether from_spec() accepts a spec at 1 to 4 sections.
    template <typename S>
    bool accepted(std::size_t sections, const catenae::svf_spec<S>& s) {
        if (sections == 1) {
            return catenae::svf_design<S, 1>::from_spec(s).has_value();
        }
        if (sections == 2) {
            return catenae::svf_design<S, 2>::from_spec(s).has_value();
        }
        if (sections == 3) {
            return catenae::svf_design<S, 3>::from_spec(s).has_value();
        }
        return catenae::svf_design<S, 4>::from_spec(s).has_value();
    }

    // from_spec() refuses each case of the card with the status it lists.
    //
    // @relation(CAT-SVF-DESIGN-009, scope=function)
    TYPED_TEST(svf_design_formats, MakeRefusesWhatItsCardLists) {
        using sample                         = TypeParam;
        using real                           = typename catenae::svf_spec<sample>::real;
        constexpr real                  nan  = std::numeric_limits<real>::quiet_NaN();
        constexpr real                  inf  = std::numeric_limits<real>::infinity();
        const catenae::svf_spec<sample> good = spec<sample>(svf_response::lowpass, 0.1, 1.0);
        const catenae::svf_spec<sample> bell = spec<sample>(svf_response::bell, 0.1, 1.0, 6.0);

        // Not finite, or a Q not above 0: invalid_argument.
        EXPECT_EQ(refused(1, good.with_response(static_cast<svf_response>(10))), status::invalid_argument);
        EXPECT_EQ(refused(1, good.with_frequency(nan)), status::invalid_argument);
        EXPECT_EQ(refused(1, good.with_frequency(inf)), status::invalid_argument);
        EXPECT_EQ(refused(4, good.with_frequency(-inf)), status::invalid_argument);
        EXPECT_EQ(refused(1, good.with_q(nan)), status::invalid_argument);
        EXPECT_EQ(refused(1, good.with_q(inf)), status::invalid_argument);
        EXPECT_EQ(refused(1, good.with_q(real{0})), status::invalid_argument);
        EXPECT_EQ(refused(1, good.with_q(real{-1})), status::invalid_argument);
        EXPECT_EQ(refused(2, good.with_resonance(nan)), status::invalid_argument);
        EXPECT_EQ(refused(1, good.with_response(svf_response::morph).with_position(nan)), status::invalid_argument);
        EXPECT_EQ(refused(1, bell.with_gain_db(nan)), status::invalid_argument);
        EXPECT_EQ(refused(1, bell.with_gain_db(inf)), status::invalid_argument);

        // Outside its bounds: out_of_range.
        const real low  = catenae::svf_min_frequency<sample>;
        const real high = catenae::svf_max_frequency<sample>;
        EXPECT_EQ(refused(1, good.with_frequency(low * static_cast<real>(0.99))), status::out_of_range);
        EXPECT_EQ(refused(1, good.with_frequency(real{0})), status::out_of_range);
        EXPECT_EQ(refused(2, good.with_frequency(static_cast<real>(-0.1))), status::out_of_range);
        EXPECT_EQ(refused(1, good.with_frequency(static_cast<real>(0.5))), status::out_of_range);
        EXPECT_EQ(refused(4, good.with_frequency(high + (static_cast<real>(0.5) - high) / 2)), status::out_of_range);
        EXPECT_EQ(refused(1, good.with_q(static_cast<real>(0.06))), status::out_of_range);
        EXPECT_EQ(refused(1, good.with_q(static_cast<real>(100.5))), status::out_of_range);
        EXPECT_EQ(refused(2, good.with_resonance(static_cast<real>(-0.01))), status::out_of_range);
        EXPECT_EQ(refused(3, good.with_resonance(static_cast<real>(1.01))), status::out_of_range);
        EXPECT_EQ(refused(4, good.with_resonance(static_cast<real>(1.01))), status::out_of_range);
        EXPECT_EQ(refused(1, good.with_response(svf_response::morph).with_position(static_cast<real>(-0.01))),
                  status::out_of_range);
        EXPECT_EQ(refused(2, good.with_response(svf_response::morph).with_position(static_cast<real>(1.01))),
                  status::out_of_range);
        EXPECT_EQ(refused(1, bell.with_gain_db(static_cast<real>(24.1))), status::out_of_range);
        EXPECT_EQ(refused(1, bell.with_gain_db(static_cast<real>(-24.1))), status::out_of_range);
        EXPECT_EQ(refused(1, good.with_ramp_frames(16777217)), status::out_of_range);
        EXPECT_EQ(refused(4, good.with_ramp_frames(16777217)), status::out_of_range);
        // A bell's k is 1 / (Q A): a Q inside its bounds whose row's k is outside its own.
        EXPECT_EQ(refused(1, bell.with_q(real{100}).with_gain_db(real{24})), status::out_of_range);
        EXPECT_EQ(refused(1, bell.with_q(static_cast<real>(0.0625)).with_gain_db(real{-24})), status::out_of_range);
        // A shelf's g is its own: at a frequency bound a gain carries it outside.
        const catenae::svf_spec<sample> shelf = bell.with_gain_db(real{24});
        EXPECT_EQ(refused(1, shelf.with_response(svf_response::low_shelf).with_frequency(low)), status::out_of_range);
        EXPECT_EQ(refused(1, shelf.with_response(svf_response::high_shelf).with_frequency(high)), status::out_of_range);

        // A bell or a shelf at two sections or more: unsupported.
        for (const svf_response r : {svf_response::bell, svf_response::low_shelf, svf_response::high_shelf}) {
            EXPECT_EQ(refused(2, bell.with_response(r)), status::unsupported);
            EXPECT_EQ(refused(3, bell.with_response(r)), status::unsupported);
            EXPECT_EQ(refused(4, bell.with_response(r)), status::unsupported);
        }
    }

    // A fixed-point design is made in float and held in int32 words; from_spec() refuses a corner past
    // 0.49 and a design whose counted sums pass their limits with out_of_range.
    //
    // @relation(CAT-SVF-DESIGN-009, scope=function)
    TEST(svf_design, AFixedPointDesignIsMadeInFloat) {
        EXPECT_EQ(
            catenae::svf_design<catenae::q31>::from_spec(spec<catenae::q31>(svf_response::lowpass, 0.495)).error(),
            status::out_of_range);
        EXPECT_EQ(catenae::svf_design<catenae::q15>::from_spec(spec<catenae::q15>(svf_response::lowpass, 0.49, 100.0))
                      .error(),
                  status::out_of_range);
        EXPECT_TRUE((catenae::svf_design<catenae::q15, 1>::from_spec(spec<catenae::q15>(svf_response::lowpass, 0.1))
                         .has_value()));
        EXPECT_TRUE((catenae::svf_design<catenae::q31, 2>::from_spec(spec<catenae::q31>(svf_response::lowpass, 0.1))
                         .has_value()));
        EXPECT_TRUE(
            (catenae::svf_design<catenae::q4_27, 4>::from_spec(spec<catenae::q4_27>(svf_response::highpass, 0.1))
                 .has_value()));
        static_assert(std::is_same<catenae::svf_spec<catenae::q31>::real, float>::value, "made in float");
        static_assert(std::is_same<catenae::svf_design<catenae::q15>::word_type, std::int32_t>::value, "an int32");
    }

    // from_spec() reads no member its response does not: a NaN there changes nothing.
    //
    // @relation(CAT-SVF-DESIGN-010, scope=function)
    TYPED_TEST(svf_design_formats, MakeReadsNoMemberItsResponseDoesNot) {
        using sample        = TypeParam;
        using real          = typename catenae::svf_spec<sample>::real;
        constexpr real nan  = std::numeric_limits<real>::quiet_NaN();
        const auto     same = [](const auto& a, const auto& b) {
            return same_bytes(a.rows(), b.rows()) && same_bytes(a.derived(), b.derived())
                   && a.tail_frames() == b.tail_frames() && a.practical_tail_frames() == b.practical_tail_frames()
                   && same_bytes(a.numbers().nominal_latency, b.numbers().nominal_latency)
                   && same_bytes(a.numbers().latency_deviation, b.numbers().latency_deviation)
                   && same_bytes(a.numbers().flush_residue, b.numbers().flush_residue);
        };
        const catenae::svf_spec<sample> low = spec<sample>(svf_response::lowpass, 0.1, 2.0, 3.0, 0.4, 0.5);
        // One section: the resonance, the position and the gain.
        EXPECT_TRUE(
            same(made1<sample>(low), made1<sample>(low.with_resonance(nan).with_position(nan).with_gain_db(nan))));
        // Two to four: the Q, the position and the gain.
        EXPECT_TRUE(same(made2<sample>(low), made2<sample>(low.with_q(nan).with_position(nan).with_gain_db(nan))));
        EXPECT_TRUE(same(made3<sample>(low), made3<sample>(low.with_q(nan).with_position(nan).with_gain_db(nan))));
        EXPECT_TRUE(same(made4<sample>(low),
                         made4<sample>(low.with_q(real{-3}).with_position(real{7}).with_gain_db(real{99}))));
        // A morph reads its position and not the gain; a bell its gain and not the position.
        const catenae::svf_spec<sample> morph = low.with_response(svf_response::morph);
        EXPECT_TRUE(same(made1<sample>(morph), made1<sample>(morph.with_gain_db(nan).with_resonance(nan))));
        const catenae::svf_spec<sample> bell = low.with_response(svf_response::bell);
        EXPECT_TRUE(same(made1<sample>(bell), made1<sample>(bell.with_position(nan).with_resonance(nan))));
    }

    // from_spec() accepts its bounds themselves, at every section count.
    //
    // @relation(CAT-SVF-DESIGN-011, scope=function)
    TYPED_TEST(svf_design_formats, MakeAcceptsItsBounds) {
        using sample    = TypeParam;
        using real      = typename catenae::svf_spec<sample>::real;
        const real low  = catenae::svf_min_frequency<sample>;
        const real high = catenae::svf_max_frequency<sample>;
        for (const svf_response r :
             {svf_response::lowpass, svf_response::highpass, svf_response::bandpass, svf_response::notch,
              svf_response::allpass, svf_response::peak, svf_response::morph}) {
            for (const real f : {low, high}) {
                const catenae::svf_spec<sample> s =
                    spec<sample>(r, 0.1, 1.0).with_frequency(f).with_ramp_frames(16777216);
                for (const double q : {0.0625, 100.0}) {
                    EXPECT_TRUE(accepted(1, s.with_q(static_cast<real>(q))))
                        << svf_reference::name_of(r) << " at " << static_cast<double>(f) << ", Q " << q;
                }
                for (const double resonance : {0.0, 1.0}) {
                    for (const double position : {0.0, 1.0}) {
                        const catenae::svf_spec<sample> at =
                            s.with_resonance(static_cast<real>(resonance)).with_position(static_cast<real>(position));
                        EXPECT_TRUE(accepted(1, at));
                        EXPECT_TRUE(accepted(2, at)) << svf_reference::name_of(r) << " at " << static_cast<double>(f);
                        EXPECT_TRUE(accepted(3, at)) << svf_reference::name_of(r) << " at " << static_cast<double>(f);
                        EXPECT_TRUE(accepted(4, at)) << svf_reference::name_of(r) << " at " << static_cast<double>(f);
                    }
                }
            }
        }
        // The gain's bounds, and a bell's Q where its row's k is at its own: 1 / (Q A).
        for (const svf_response r : {svf_response::bell, svf_response::low_shelf, svf_response::high_shelf}) {
            for (const double gain : {-24.0, 24.0}) {
                EXPECT_TRUE(accepted(1, spec<sample>(r, 0.1, 1.0, gain)))
                    << svf_reference::name_of(r) << " of " << gain;
            }
        }
        EXPECT_TRUE(accepted(1, spec<sample>(svf_response::bell, 0.1, 25.0, 24.0)));
        EXPECT_TRUE(accepted(1, spec<sample>(svf_response::bell, 0.1, 1.0, -24.0)));
        EXPECT_EQ(made2<sample>(spec<sample>(svf_response::lowpass, 0.1).with_ramp_frames(16777216)).ramp_frames(),
                  16777216U);
    }

    /// The designs of one section a grid holds at `f`: response `r` across the Qs.
    template <typename S, typename Visit>
    void over_the_qs(double f, svf_response r, Visit& visit) {
        for (const double q : {0.0625, 0.5, butter, 2.0, 10.0, 100.0}) {
            const double gain = svf_reference::reads_gain(r) ? (q < 1.0 ? -12.0 : 12.0) : 0.0;
            const auto   d    = catenae::svf_design<S, 1>::from_spec(spec<S>(r, f, q, gain, 0.3));
            if (d.has_value()) { // a shelf at a frequency bound, a bell's k past its own
                visit(*d, r);
            }
        }
    }

    /// The designs a grid holds: every response at one section across the Qs, and the cascades
    /// across four resonances, at each of `frequencies`.
    template <typename S, typename Visit>
    void over_the_grid(const std::vector<double>& frequencies, Visit&& visit) {
        for (const double f : frequencies) {
            for (const svf_response r : svf_reference::every_response) {
                over_the_qs<S>(f, r, visit);
                if (!svf_reference::reads_gain(r)) {
                    for (const double resonance : {0.0, 0.5, 0.95, 1.0}) {
                        visit(made2<S>(spec<S>(r, f, 1.0, 0.0, 0.3, resonance)), r);
                        visit(made4<S>(spec<S>(r, f, 1.0, 0.0, 0.3, resonance)), r);
                    }
                }
            }
        }
    }

    template <typename S>
    std::vector<double> log_grid(std::size_t points) {
        const auto          low  = static_cast<double>(catenae::svf_min_frequency<S>);
        const auto          high = static_cast<double>(catenae::svf_max_frequency<S>);
        std::vector<double> f;
        // Half from the lowest corner up to a quarter of the rate, half the same distances
        // below half the rate.
        for (std::size_t i = 0; i < points; ++i) {
            const double t = static_cast<double>(i) / static_cast<double>(points - 1);
            f.push_back(low * std::pow(0.25 / low, t));
        }
        for (std::size_t i = 0; i + 1 < points; ++i) {
            const double t = static_cast<double>(i) / static_cast<double>(points - 1);
            f.push_back(0.5 - (0.5 - high) * std::pow(0.25 / (0.5 - high), t));
        }
        return f;
    }

    // Every design from_spec() accepts has words that are damped as its row asks: the damping of
    // the words as they are held, computed here exactly, is above 0 and within an eighth of the
    // row's.
    //
    // @relation(CAT-SVF-DESIGN-012, scope=function)
    TYPED_TEST(svf_design_formats, TheWordsAreDampedAsTheirRowAsks) {
        using sample = TypeParam;
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<double> frequencies = log_grid<sample>(3);
#else
        const std::vector<double> frequencies = log_grid<sample>(40);
#endif
        double      worst    = 0.0;
        double      apart    = 0.0;
        std::size_t designs  = 0;
        const auto  check_it = [&](const auto& d, svf_response) {
            ++designs;
            for (std::size_t s = 0; s < d.rows().size(); ++s) {
                const sample g     = d.rows()[s][0];
                const sample k     = d.rows()[s][1];
                const sample a1    = d.derived()[s][0];
                const sample a2    = d.derived()[s][1];
                const sample half  = svf_reference::half_damping(g, a1, a2);
                const sample ideal = k * a2;
                EXPECT_GT(half, sample{0});
                const double off = std::fabs(static_cast<double>(half) / static_cast<double>(ideal) - 1.0);
                EXPECT_LE(off, 0.125);
                worst = std::max(worst, off);
                // The library's own, which uses no fused multiply-add, is this one.
                const sample mine = catenae::detail::svf_half_damping(g, a1, a2);
                apart = std::max(apart, std::fabs(static_cast<double>(mine) / static_cast<double>(half) - 1.0));
                EXPECT_TRUE(catenae::detail::svf_damped(g, k, a1, a2));
            }
        };
        over_the_grid<sample>(frequencies, check_it);
        std::printf("%s: over %u designs the words' damping is their row's within %.2e of it; the library's own "
                    "is the exact one within %.1e\n",
                    is_double<sample> ? "double" : "float", static_cast<unsigned>(designs), worst, apart);
        // Measured on the hosted Linux leg: 1.73 % in float and 5.0e-10 in double, each the
        // rounding of a1 beside a damping as small as k a2 at the lowest corner.
        EXPECT_LE(worst, is_double<sample> ? 2e-9 : 0.03);
        EXPECT_LE(apart, is_double<sample> ? 1e-15 : 1e-6);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figures, each to its last digit: 1.73 % over its 8,982 float designs,
        // and 5.0e-10 in double.
        EXPECT_NEAR(worst, is_double<sample> ? 5.0e-10 : 1.73e-2, is_double<sample> ? 0.05e-10 : 0.005e-2);
        if (!is_double<sample>) {
            EXPECT_EQ(designs, 8982U);
        }
#endif
    }

    // A float design's row is the double design's.
    //
    // @relation(CAT-SVF-DESIGN-013, scope=function)
    TEST(svf_design, AFloatDesignsRowIsTheDoubleDesigns) {
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<double> frequencies = log_grid<float>(4);
#else
        const std::vector<double> frequencies = log_grid<float>(200);
#endif
        double worst_g = 0.0;
        double worst   = 0.0;
        for (const double f : frequencies) {
            for (const svf_response r : svf_reference::every_response) {
                const double gain = svf_reference::reads_gain(r) ? 6.0 : 0.0;
                const auto   s    = spec<float>(r, f, 2.0, gain, 0.3);
                const auto   in_f = catenae::svf_design<float, 1>::from_spec(s);
                // The double design of the numbers the float spec holds.
                const auto in_d = catenae::svf_design<double, 1>::from_spec(
                    spec<double>(r, static_cast<double>(s.frequency), static_cast<double>(s.q),
                                 static_cast<double>(s.gain_db), static_cast<double>(s.position)));
                if (!in_f.has_value() || !in_d.has_value()) {
                    continue; // a shelf at a frequency bound
                }
                const row a = svf_reference::as_row(in_f->rows()[0]);
                const row b = svf_reference::as_row(in_d->rows()[0]);
                worst_g     = std::max(worst_g, std::fabs(a.g - b.g) / b.g);
                worst       = std::max(
                    {worst, relative(a.k, b.k), relative(a.m0, b.m0), relative(a.m1, b.m1), relative(a.m2, b.m2)});
            }
        }
        std::printf("a float design against the double design of the same numbers: g within %.2e of it, k and the "
                    "mixes within %.2e\n",
                    worst_g, worst);
        // Measured on the hosted Linux leg: 1.7e-7 and 6.9e-8. Another maths library's tan and
        // exp in float round otherwise, so each bound has room.
        EXPECT_LE(worst_g, 2e-6);
        EXPECT_LE(worst, 2e-6);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figures, each to its last digit.
        EXPECT_NEAR(worst_g, 1.7e-7, 0.05e-7);
        EXPECT_NEAR(worst, 6.9e-8, 0.05e-8);
#endif
    }

    // A float design is made in float: the spec, the designer's request and the rows are
    // float's, so nothing of from_spec() is in double. What holds that to the linker is the gated
    // image, `link_gate.SvfFloatDesignerHasNoSoftwareDouble`, on the cores without a
    // double-precision unit.
    //
    // @relation(CAT-SVF-DESIGN-014, scope=function)
    TEST(svf_design, AFloatDesignIsMadeInFloat) {
        static_assert(std::is_same<catenae::svf_spec<float>::real, float>::value, "a float spec");
        static_assert(std::is_same<decltype(catenae::svf_spec<float>::frequency), float>::value, "in float");
        static_assert(std::is_same<catenae::svf_design<float, 4>::real, float>::value, "a float designer");
        static_assert(std::is_same<catenae::svf_design<float, 4>::word_type, float>::value, "float words");
        static_assert(std::is_same<decltype(catenae::svf_min_frequency<float>), const float>::value, "a float bound");
        static_assert(std::is_same<catenae::svf_spec<double>::real, double>::value, "a double spec");
        static_assert(sizeof(catenae::svf_design<float, 4>)
                          == 4 * 7 * sizeof(float) + sizeof(catenae::svf_numbers) + sizeof(std::size_t),
                      "seven words a section, the numbers and the ramp");
        const auto d = made4<float>(spec<float>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 0.5, 96));
        EXPECT_EQ(d.ramp_frames(), 96U);
    }

    template <typename S, std::size_t Sections>
    double nominal_by_phase(const catenae::svf_design<S, Sections>& d, double reference) {
        const std::vector<row> rows = svf_reference::rows_of(d);
        const double           h    = 1e-6 * std::min(1.0, rows[0].g);
        if (svf_reference::is(reference, 0.0)) {
            return svf_reference::group_delay_by_phase(rows, 0.0, h);
        }
        if (std::isinf(reference)) {
            // About Nyquist, where tan runs through its pole: a step that keeps it finite.
            return svf_reference::group_delay_by_phase(rows, pi, 1e-6 * std::min(1.0, 1.0 / rows[0].g));
        }
        return svf_reference::group_delay_by_phase(rows, 2.0 * std::atan(rows[0].g), h);
    }

    /// The group delay of the filter a design's words make, its `a1` and `a2` as they are held,
    /// at a prototype frequency of its rows: each section as the row whose transfer function its
    /// words' is, `a1 s^2 + (1 - a1 - g a2) s + g a2` under the same mixes.
    template <typename S, std::size_t Sections>
    double delay_of_the_words(const catenae::svf_design<S, Sections>& d, double reference) {
        double sum = 0.0;
        for (std::size_t i = 0; i < Sections; ++i) {
            const row    w    = svf_reference::as_row(d.rows()[i]);
            const double a1   = static_cast<double>(d.derived()[i][0]);
            const double a2   = static_cast<double>(d.derived()[i][1]);
            const double low  = w.g * a2;
            const double half = (1.0 - a1) - low;
            const double root = std::sqrt(a1 * low);
            row          held = w;
            held.g            = std::sqrt(low / a1);
            held.k            = half / root;
            // A mix that leaves no middle term in the row leaves none in the words.
            held.m1 = svf_reference::is(w.m0 * w.k + w.m1, 0.0) ? -w.m0 * held.k : w.m1 * a2 / root;
            sum += svf_reference::delay_at(held, std::isinf(reference) ? reference : reference * w.g / held.g);
        }
        return sum;
    }

    // The nominal latency is the group delay of the design's words at the response's reference:
    // DC, the corner for a band-pass and the first half of a morph, Nyquist for a high-pass. In
    // float the words' own rounding moves it from their row's.
    //
    // @relation(CAT-SVF-DESIGN-015, scope=function)
    TYPED_TEST(svf_design_formats, TheNominalLatencyIsTheGroupDelayAtItsReference) {
        using sample = TypeParam;
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<double> frequencies = {0.01, 0.3};
#else
        const std::vector<double> frequencies = {0.001, 0.01, 0.1, 0.3, 0.45};
#endif
        // How far the stated nominal may be from the row's closed form and from the words' delay.
        constexpr double to_row   = is_double<sample> ? 2e-6 : 5e-3;
        constexpr double to_words = 2e-6;
        double           worst    = 0.0;
        double           apart    = 0.0;
        std::size_t      designs  = 0;
        const auto       check_it = [&](const auto& d, svf_response r) {
            ++designs;
            const double           reference = svf_reference::reference_of(r, 0.3);
            const std::vector<row> rows      = svf_reference::rows_of(d);
            double                 closed    = 0.0;
            for (const row& w : rows) {
                closed += svf_reference::delay_at(w, reference);
            }
            const double numeric = nominal_by_phase(d, reference);
            const auto   stated  = static_cast<double>(d.latency().nominal);
            const double scale   = std::max(1.0, std::fabs(closed));
            // The closed form against the phase's slope, and the design against the closed form.
            EXPECT_LE(std::fabs(closed - numeric) / scale, 2e-4) << svf_reference::name_of(r) << ", " << rows[0].g;
            EXPECT_LE(std::fabs(stated - closed) / scale, to_row) << svf_reference::name_of(r) << ", " << rows[0].g;
            const double of_words = std::fabs(stated - delay_of_the_words(d, reference)) / scale;
            EXPECT_LE(of_words, to_words) << svf_reference::name_of(r) << ", " << rows[0].g;
            worst = std::max(worst, std::fabs(stated - numeric) / scale);
            apart = std::max(apart, of_words);
        };
        over_the_grid<sample>(frequencies, check_it);
        // A morph past its high-pass stop is referred to DC, and at the stop itself to the corner.
        for (const double position : {0.5, 0.500001, 0.6, 0.75, 0.9, 1.0}) {
            const auto   d         = made<sample>(spec<sample>(svf_response::morph, 0.01, butter, 0.0, position));
            const row    w         = svf_reference::as_row(d.rows()[0]);
            const double reference = svf_reference::reference_of(svf_response::morph, position);
            EXPECT_NEAR(static_cast<double>(d.latency().nominal), svf_reference::delay_at(w, reference), 1e-3)
                << position;
        }
        std::printf("%s: over %u designs the nominal latency is the phase's slope at its reference within %.1e for "
                    "its rows and its words' delay within %.1e\n",
                    is_double<sample> ? "double" : "float", static_cast<unsigned>(designs), worst, apart);
        EXPECT_LE(worst, to_row);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figures, each to its last digit.
        if (is_double<sample> || quoted_to_the_digit) {
            EXPECT_NEAR(worst, is_double<sample> ? 1.8e-7 : 3.3e-3, is_double<sample> ? 0.05e-7 : 0.05e-3);
            EXPECT_NEAR(apart, is_double<sample> ? 5.4e-8 : 4.3e-7, is_double<sample> ? 0.05e-8 : 0.05e-7);
        }
#endif
        // The card's step: 22.523 frames just before a morph's reference changes, 22.501 just after.
        EXPECT_NEAR(static_cast<double>(
                        made<sample>(spec<sample>(svf_response::morph, 0.01, butter, 0.0, 0.5)).latency().nominal),
                    22.523, 0.002);
        EXPECT_NEAR(static_cast<double>(
                        made<sample>(spec<sample>(svf_response::morph, 0.01, butter, 0.0, 0.50001)).latency().nominal),
                    22.501, 0.002);
    }

    // A nominal latency can be below 0: the group delay at DC of a boost. A limit; a chain adds
    // it as it is.
    //
    // @relation(CAT-SVF-DESIGN-016, scope=function)
    TYPED_TEST(svf_design_formats, ABoostsNominalLatencyIsBelowZero) {
        using sample = TypeParam;
        EXPECT_NEAR(
            static_cast<double>(made<sample>(spec<sample>(svf_response::bell, 0.01, butter, 12.0)).latency().nominal),
            -33.617, 0.005);
        EXPECT_NEAR(static_cast<double>(
                        made<sample>(spec<sample>(svf_response::low_shelf, 0.01, butter, -12.0)).latency().nominal),
                    -15.854, 0.005);
        EXPECT_NEAR(static_cast<double>(
                        made<sample>(spec<sample>(svf_response::high_shelf, 0.01, butter, 12.0)).latency().nominal),
                    -15.854, 0.005);
        // A cut's is above it.
        EXPECT_GT(made<sample>(spec<sample>(svf_response::bell, 0.01, butter, -12.0)).latency().nominal, 0.0f);
    }

    /// The deviation of a design by a dense search under the card's band rule: `points` to a
    /// span of eight decades about the corner, with DC.
    template <typename S, std::size_t Sections>
    double dense_deviation(const catenae::svf_design<S, Sections>& d, svf_response r, double position,
                           std::size_t points) {
        const std::vector<row> rows       = svf_reference::rows_of(d);
        const bool             everything = r == svf_response::allpass || svf_reference::reads_gain(r);
        double                 nominal    = 0.0;
        for (const row& w : rows) {
            nominal += svf_reference::delay_at(w, svf_reference::reference_of(r, position));
        }
        std::vector<double> gain(points + 1);
        std::vector<double> delay(points + 1);
        double              largest = 0.0;
        for (std::size_t i = 0; i <= points; ++i) {
            const double x =
                i == 0 ? 0.0
                       : std::pow(10.0, -4.0 + 8.0 * static_cast<double>(i - 1) / static_cast<double>(points - 1));
            double p = 1.0;
            double t = 0.0;
            for (const row& w : rows) {
                p *= svf_reference::power_gain(w, x);
                t += svf_reference::delay_at(w, x);
            }
            gain[i]  = p;
            delay[i] = t;
            largest  = std::max(largest, p);
        }
        double deviation = 0.0;
        for (std::size_t i = 0; i <= points; ++i) {
            if (everything || gain[i] >= svf_reference::half_power * largest) {
                deviation = std::max(deviation, std::fabs(delay[i] - nominal));
            }
        }
        return deviation;
    }

    // The deviation is the largest departure from the nominal over the card's points, within
    // the band. It is a definition and not a bound: against a dense search under the same band
    // rule it is under, and over, by no more than these margins.
    //
    // @relation(CAT-SVF-DESIGN-017, scope=function)
    TEST(svf_design, TheDeviationIsWithinItsMarginsOfADenseSearch) {
#if defined(CATENAE_TEST_EMULATED)
        // At 4,001 points the search misses a notch's whole peak, which the design's own points
        // find; at 40,001 it is under by 1.62 % and over by 2.89 %, as the emulated legs print.
        const std::vector<double> frequencies = {0.01};
        constexpr std::size_t     points      = 40001;
        constexpr double          margin      = 0.10; // a search this coarse misses more than the design does
#else
        const std::vector<double> frequencies = {0.001, 0.01, 0.1, 0.3, 0.45};
        constexpr std::size_t     points      = 400001;
        constexpr double          margin      = 0.0;
#endif
        double      under    = 0.0;
        double      over     = 0.0;
        std::size_t designs  = 0;
        const auto  check_it = [&](const auto& d, svf_response r) {
            ++designs;
            const double dense  = dense_deviation(d, r, 0.3, points);
            const auto   stated = static_cast<double>(d.latency().deviation);
            const double scale  = std::max(dense, 1e-3);
            under               = std::max(under, (dense - stated) / scale);
            over                = std::max(over, (stated - dense) / scale);
        };
        over_the_grid<double>(frequencies, check_it);
        for (const double position : {0.0, 0.1, 0.25, 0.4, 0.5, 0.6, 0.75, 0.9, 1.0}) {
            for (const double q : {0.5, butter, 5.0}) {
                const auto   d      = made<double>(spec<double>(svf_response::morph, 0.01, q, 0.0, position));
                const double dense  = dense_deviation(d, svf_response::morph, position, points);
                const auto   stated = static_cast<double>(d.latency().deviation);
                under               = std::max(under, (dense - stated) / std::max(dense, 1e-3));
                over                = std::max(over, (stated - dense) / std::max(dense, 1e-3));
                ++designs;
            }
        }
        std::printf("over %u designs the deviation is under a dense search of %u points by at most %.2f %% and over "
                    "it by at most %.2f %%\n",
                    static_cast<unsigned>(designs), static_cast<unsigned>(points), 100.0 * under, 100.0 * over);
        // Measured on the hosted Linux leg: 1.62 % under and 0.47 % over, where the dense search is
        // the one that misses the band's edge.
        EXPECT_LE(under, 0.025 + margin);
        EXPECT_LE(over, 0.02 + margin);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figures, each to its last digit.
        EXPECT_NEAR(under, 0.0162, 0.00005);
        EXPECT_NEAR(over, 0.0047, 0.00005);
#endif
        // A sharp band-pass, whose band lies between two of the grid's points: the points the
        // design knows and the band's edges find its deviation, which the grid alone would not.
        for (const double f : frequencies) {
            const auto   sharp = made<double>(spec<double>(svf_response::bandpass, f, 10.0));
            const double dense = dense_deviation(sharp, svf_response::bandpass, 0.0, points);
            std::printf(
                "a band-pass of Q 10 at %.3g of the rate: a deviation of %.1f frames, %.1f by the dense search\n", f,
                static_cast<double>(sharp.latency().deviation), dense);
            EXPECT_GT(static_cast<double>(sharp.latency().deviation), 0.9 * dense);
        }
    }

    // The same of the cuts of every order, whose sharpest pair a resonance narrows: between two of the card's points
    // a resonant cut's delay can turn more than any design's of the grid above does. Resonances in tenths, and the
    // corner and the resonance at which a sweep in hundredths found each order the furthest under.
    //
    // @relation(CAT-SVF-DESIGN-017, scope=function)
    TEST(svf_design, ACutsDeviationIsWithinItsMarginOfADenseSearch) {
#if defined(CATENAE_TEST_EMULATED)
        constexpr std::size_t points = 40001;
        constexpr int         steps  = 1;
#else
        constexpr std::size_t points = 400001;
        constexpr int         steps  = 10;
#endif
        double     under    = 0.0;
        double     over     = 0.0;
        unsigned   designs  = 0;
        const auto check_it = [&](svf_response r, std::uint32_t order, double f, double resonance) {
            const auto   d      = made4<double>(spec<double>(r, f, 1.0, 0.0, 0.0, resonance).with_order(order));
            const double dense  = dense_deviation(d, r, 0.0, points);
            const auto   stated = static_cast<double>(d.latency().deviation);
            under               = std::max(under, (dense - stated) / std::max(dense, 1e-3));
            over                = std::max(over, (stated - dense) / std::max(dense, 1e-3));
            ++designs;
        };
        for (std::uint32_t order = 1; order <= 8; ++order) {
            for (int z = 0; z < steps; ++z) {
                check_it(svf_response::lowpass, order, 0.14, static_cast<double>(z) / steps);
                check_it(svf_response::highpass, order, 0.36, static_cast<double>(z) / steps);
            }
        }
        constexpr std::array<std::array<double, 2>, 5> furthest = {
            {{0.12, 0.55}, {0.14, 0.372}, {0.14, 0.26}, {0.14, 0.16}, {0.15, 0.02}}};
        for (std::uint32_t order = 2; order <= 6; ++order) {
            check_it(svf_response::lowpass, order, furthest[order - 2][0], furthest[order - 2][1]);
        }
        std::printf("over %u cuts of orders 1 to 8 the deviation is under a dense search of %u points by at most "
                    "%.2f %% and over it by at most %.2f %%\n",
                    designs, static_cast<unsigned>(points), 100.0 * under, 100.0 * over);
        EXPECT_LE(under, 0.025);
        EXPECT_LE(over, 0.02);
#if !defined(CATENAE_TEST_EMULATED)
        EXPECT_NEAR(under, 0.0196, 0.00005); // the requirement's figure, to its last digit
#endif
    }

    // A float design's latency is the double design's within what its words' rounding moves the
    // filter, a Butterworth's among them, whose cutoff is on the band's edge at half power and
    // inside it at the card's threshold.
    //
    // @relation(CAT-SVF-DESIGN-018, scope=function)
    TEST(svf_design, AFloatDesignsDeviationIsTheDoubleDesigns) {
        double worst = 0.0;
        for (const double f : {0.001, 0.01, 0.1, 0.3}) {
            for (const svf_response r : svf_reference::every_response) {
                for (const double q : {0.5, butter, 5.0}) {
                    const double gain = svf_reference::reads_gain(r) ? 9.0 : 0.0;
                    const auto   s    = spec<float>(r, f, q, gain, 0.3);
                    const auto   a    = made<float>(s);
                    const auto   b =
                        made<double>(spec<double>(r, static_cast<double>(s.frequency), static_cast<double>(s.q),
                                                  static_cast<double>(s.gain_db), static_cast<double>(s.position)));
                    worst = std::max(worst, relative(static_cast<double>(a.latency().deviation),
                                                     static_cast<double>(b.latency().deviation)));
                    worst = std::max(worst, relative(static_cast<double>(a.latency().nominal),
                                                     static_cast<double>(b.latency().nominal)));
                }
                if (!svf_reference::reads_gain(r)) {
                    for (const double resonance : {0.0, 0.5, 1.0}) {
                        const auto s = spec<float>(r, f, 1.0, 0.0, 0.3, resonance);
                        const auto a = made4<float>(s);
                        const auto b = made4<double>(spec<double>(r, static_cast<double>(s.frequency), 1.0, 0.0,
                                                                  static_cast<double>(s.position),
                                                                  static_cast<double>(s.resonance)));
                        worst        = std::max(worst, relative(static_cast<double>(a.latency().deviation),
                                                                static_cast<double>(b.latency().deviation)));
                    }
                }
            }
        }
        std::printf("a float design's latency against the double design's of the same numbers: within %.2e of it\n",
                    worst);
        EXPECT_LE(worst, 2e-3);
#if !defined(CATENAE_TEST_EMULATED)
        if (quoted_to_the_digit) {
            EXPECT_NEAR(worst, 1.20e-3, 0.005e-3); // the requirement's figure, to its last digit
        }
#endif
        // A high-pass of four sections at 0.01: 145.888 frames in float and 145.887 in double, and
        // 59.039 of two.
        const auto f4 = made4<float>(spec<float>(svf_response::highpass, 0.01));
        const auto d4 = made4<double>(spec<double>(svf_response::highpass, 0.01));
        EXPECT_NEAR(static_cast<double>(f4.latency().deviation), 145.887, 0.01);
        EXPECT_NEAR(static_cast<double>(d4.latency().deviation), 145.887, 0.01);
        EXPECT_NEAR(static_cast<double>(made2<float>(spec<float>(svf_response::highpass, 0.01)).latency().deviation),
                    59.039, 0.01);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's 145.888 frames in float and 145.887 in double, each to its last digit.
        if (quoted_to_the_digit) {
            EXPECT_NEAR(static_cast<double>(f4.latency().deviation), 145.888, 0.0005);
        }
        EXPECT_NEAR(static_cast<double>(d4.latency().deviation), 145.887, 0.0005);
#endif
    }

    // The lower a float design's corner, the further its words' rounding takes the filter, and the
    // latency it states with it: the stated nominal is the words' own delay, and departs from the
    // one a double design of the same numbers states by percents near 1e-4 of the rate.
    //
    // @relation(CAT-SVF-DESIGN-034, scope=function)
    TEST(svf_design, AFloatDesignsLatencyAtItsLowestCorners) {
        struct band {
            double corner;
            double nominal;   // the requirement's figures: how far from the double design's
            double deviation; //
        };
        for (const band& b : {band{1e-4, 0.0364, 0.0223}, band{2e-4, 0.0175, 0.0109}, band{5e-4, 0.00742, 0.00468},
                              band{1e-3, 0.00279, 0.00214}}) {
            double nominal   = 0.0;
            double deviation = 0.0;
            double apart     = 0.0;
            int    count     = 0;
            for (const svf_response r : svf_reference::every_response) {
                for (const double q : {0.1, 0.5, butter, 2.0, 10.0, 100.0}) {
                    for (int step = 0; step < 8; ++step) {
                        const auto s             = spec<float>(r, b.corner * (1.0 + 0.01 * step), q,
                                                   svf_reference::reads_gain(r) ? 9.0 : 0.0, 0.3);
                        const auto made_in_float = catenae::svf_design<float>::from_spec(s);
                        if (!made_in_float.has_value()) {
                            continue; // a low shelf's own corner is under float's lowest at 1e-4
                        }
                        const auto f = *made_in_float;
                        const auto d =
                            made<double>(spec<double>(r, static_cast<double>(s.frequency), static_cast<double>(s.q),
                                                      static_cast<double>(s.gain_db), static_cast<double>(s.position)));
                        ++count;
                        const auto stated = static_cast<double>(f.latency().nominal);
                        const auto want   = static_cast<double>(d.latency().nominal);
                        const auto wide   = static_cast<double>(d.latency().deviation);
                        nominal   = std::max(nominal, std::fabs(stated - want) / std::max(1.0, std::fabs(want)));
                        deviation = std::max(deviation, std::fabs(static_cast<double>(f.latency().deviation) - wide)
                                                            / std::max(1.0, wide));
                        apart     = std::max(apart,
                                             std::fabs(stated - delay_of_the_words(f, svf_reference::reference_of(r, 0.3)))
                                                 / std::max(1.0, std::fabs(stated)));
                    }
                }
            }
            std::printf("float, from %g of the rate, %d designs: the nominal latency is the double design's within "
                        "%.3g of it and its own words' within %.2g, the deviation within %.3g\n",
                        b.corner, count, nominal, apart, deviation);
            EXPECT_GT(count, 400) << b.corner;
            EXPECT_LE(apart, 1e-5) << b.corner;
            EXPECT_LE(nominal, 1.5 * b.nominal) << b.corner;
            EXPECT_LE(deviation, 1.5 * b.deviation) << b.corner;
            if (quoted_to_the_digit) {
                EXPECT_NEAR(nominal, b.nominal, 0.005 * b.nominal) << b.corner;
                EXPECT_NEAR(deviation, b.deviation, 0.005 * b.deviation) << b.corner;
            }
        }
    }

    template <typename S>
    constexpr std::size_t longest_run =
#if defined(CATENAE_TEST_EMULATED)
        20000;
#else
        4000000;
#endif

    // Each tail is never shorter than the stage's own decay, nor much longer. The practical
    // tail is held against the count over the words' transition to 120 dB, from both sides. The
    // exact tail is held from below against the stage's own kernel, run in S from states near
    // the largest its type holds: after the tail's frames the output is within the residue and
    // stays there. From above it is held against the count over the type's whole range, which
    // is further than the tail goes.
    //
    // @relation(CAT-SVF-DESIGN-019, CAT-SVF-DESIGN-022, scope=function)
    TYPED_TEST(svf_design_formats, ATailIsNeverShorterThanTheStagesOwnDecayNorMuchLonger) {
        using sample = TypeParam;
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<double> frequencies = {0.01, 0.2501};
#else
        const std::vector<double> frequencies = {
            static_cast<double>(catenae::svf_min_frequency<float>), 0.001, 0.01, 0.1, 0.2501, 0.4, 0.4999};
#endif
        constexpr double practical_nepers = 13.815510557964274;
        // The logarithm of the type's largest finite value over its smallest normal one.
        const double range_nepers    = is_double<sample> ? 1418.1791314256482 : 176.05938380262145;
        double       most_practical  = 0.0;
        double       least_practical = 2.0;
        double       most_exact      = 0.0;
        double       worst_after     = 0.0;
        std::size_t  ran             = 0;
        std::size_t  designs         = 0;
        const auto   check_it        = [&](const auto& d, svf_response) {
            ++designs;
            const std::size_t counted  = svf_reference::counted_tail(d, practical_nepers);
            const std::size_t whole    = svf_reference::counted_tail(d, range_nepers);
            const std::size_t deadbeat = 2 * d.rows().size() + 2;
            EXPECT_GE(d.practical_tail_frames(), counted);
            EXPECT_GE(d.tail_frames(), d.practical_tail_frames());
            if (counted > 64) {
                const double ratio = static_cast<double>(d.practical_tail_frames()) / static_cast<double>(counted);
                most_practical     = std::max(most_practical, ratio);
                least_practical    = std::min(least_practical, ratio);
            }
            else {
                EXPECT_LE(d.practical_tail_frames(), 2 * counted + deadbeat);
            }
            if (whole > 64) {
                most_exact = std::max(most_exact, static_cast<double>(d.tail_frames()) / static_cast<double>(whole));
            }
            else {
                EXPECT_LE(d.tail_frames(), 3 * whole + deadbeat);
            }
            if (d.tail_frames() <= longest_run<sample>) {
                ++ran;
                const std::size_t after = 512 + d.tail_frames() / 8;
                for (const double angle : {0.3, 1.9}) {
                    const svf_reference::decay found = svf_reference::decay_of(d, after, angle);
                    worst_after                      = std::max(worst_after, found.after_over_residue);
                    EXPECT_LE(found.after_over_residue, 1.0);
                }
            }
        };
        over_the_grid<sample>(frequencies, check_it);
        std::printf("%s: over %u designs the practical tail is %.3f to %.3f times the count over the words' "
                    "transition to 120 dB, and the exact tail at most %.3f times the count over the type's whole "
                    "range; of %u run from states near the largest, the output after the exact tail is at most %.3f "
                    "of the residue\n",
                    is_double<sample> ? "double" : "float", static_cast<unsigned>(designs), least_practical,
                    most_practical, most_exact, static_cast<unsigned>(ran), worst_after);
        // Measured on the hosted Linux leg: the practical tail 1.001 to 1.593 times the count in
        // float (four sections, a notch at resonance 1) and 1.001 to 1.591 in double; the exact
        // tail at most 1.028 times the count over float's range and 1.169 over double's; after it
        // the output at most 0.102 of the residue in float. The card's limits quote these.
        EXPECT_LE(most_practical, 1.75);
        EXPECT_GE(least_practical, 1.0);
        EXPECT_LE(most_exact, is_double<sample> ? 1.3 : 1.1);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figures, each to its last digit.
        EXPECT_NEAR(most_practical, is_double<sample> ? 1.591 : 1.593, 0.0005);
        EXPECT_NEAR(most_exact, is_double<sample> ? 1.169 : 1.028, 0.0005);
#endif
    }

    // The exact tail holds with the thread's flush-to-zero on and with it off. At audit the
    // stage checks the build's setting, so it runs under the other one in the boundary build only.
    //
    // @relation(CAT-SVF-DESIGN-019, scope=function)
    TEST(svf_design, ATailHoldsWithFlushToZeroOnAndOff) {
        for (const bool on : {true, false}) {
            if (catenae::detail::k_audit_level
                && catenae::detail::k_subnormal_control<float> && on != (CATENAE_FLUSH_TO_ZERO != 0)) {
                continue;
            }
            const catenae_test::flush_to_zero_scope scope(on);
            for (const double f : {0.01, 0.2501, 0.4999}) {
                for (const double q : {0.0625, butter, 20.0}) {
                    const auto d = made<float>(spec<float>(svf_response::lowpass, f, q));
                    EXPECT_LE(svf_reference::decay_of(d, 4096, 0.3).after_over_residue, 1.0) << f << ", Q " << q;
                    const auto b = made<float>(spec<float>(svf_response::bandpass, f, q));
                    EXPECT_LE(svf_reference::decay_of(b, 4096, 1.1).after_over_residue, 1.0) << f << ", Q " << q;
                }
                const auto four = made4<float>(spec<float>(svf_response::highpass, f, 1.0, 0.0, 0.0, 0.9));
                EXPECT_LE(svf_reference::decay_of(four, 4096, 0.3).after_over_residue, 1.0) << f;
            }
        }
    }

    // The card's own examples of the tails and the residue, and the deadbeat design.
    //
    // @relation(CAT-SVF-DESIGN-019, CAT-SVF-DESIGN-022, scope=function)
    TEST(svf_design, TheTailsOfItsCardsExamples) {
        const auto low = made<float>(spec<float>(svf_response::lowpass, 0.01));
        // Counts as unsigned, through named counts: newlib-nano's printf has no %zu, and where
        // std::size_t is unsigned a cast of the call itself is one to its own type.
        const std::size_t exact     = low.tail_frames();
        const std::size_t practical = low.practical_tail_frames();
        std::printf("a float low-pass at 0.01 of the rate: exact tail %u frames, practical %u, residue %.3g "
                    "(%.0f smallest normal values)\n",
                    static_cast<unsigned>(exact), static_cast<unsigned>(practical),
                    static_cast<double>(low.flush_residue()),
                    static_cast<double>(low.flush_residue()) / static_cast<double>(std::numeric_limits<float>::min()));
        EXPECT_NEAR(static_cast<double>(low.tail_frames()), 3857.0, 40.0);
        EXPECT_NEAR(static_cast<double>(low.practical_tail_frames()), 341.0, 4.0);
        EXPECT_NEAR(static_cast<double>(low.flush_residue()) / static_cast<double>(std::numeric_limits<float>::min()),
                    1005.0, 20.0);
        // The deadbeat row, g of 1 and k of 2: both poles at 0, and a tail of frames, not of none.
        const auto dead = made<float>(spec<float>(svf_response::lowpass, 0.25, 0.5));
        EXPECT_LE(dead.tail_frames(), 32U);
        EXPECT_GE(dead.tail_frames(), 4U);
        // A double stage's residue is float's smallest positive value.
        const auto in_double = made<double>(spec<double>(svf_response::lowpass, 0.01));
        EXPECT_EQ(in_double.flush_residue(), std::numeric_limits<float>::denorm_min());
        EXPECT_GT(in_double.tail_frames(), low.tail_frames());
    }

    // A tail that does not fit size_t is its largest value.
    //
    // @relation(CAT-SVF-DESIGN-023, scope=function)
    TEST(svf_design, ATailThatDoesNotFitIsTheLargestCount) {
        // Four sections at the lowest corner and resonance 1: about 4.5e9 frames.
        const auto d = made4<double>(spec<double>(svf_response::lowpass, 1e-5, 1.0, 0.0, 0.0, 1.0));
        if (sizeof(std::size_t) == 4) {
            EXPECT_EQ(d.tail_frames(), std::numeric_limits<std::size_t>::max());
        }
        else {
            EXPECT_GT(static_cast<double>(d.tail_frames()), 4294967296.0);
            EXPECT_LT(static_cast<double>(d.tail_frames()), 5e9);
        }
        EXPECT_LT(d.practical_tail_frames(), d.tail_frames());
    }

    // from_table() of a made design's rows, numbers and ramp is that design, bit for bit.
    //
    // @relation(CAT-SVF-DESIGN-020, scope=function)
    TYPED_TEST(svf_design_formats, ATableOfAMadeDesignIsThatDesign) {
        using sample    = TypeParam;
        const auto same = [](const auto& a, const auto& b) {
            return same_bytes(a.rows(), b.rows()) && same_bytes(a.derived(), b.derived())
                   && a.ramp_frames() == b.ramp_frames() && a.tail_frames() == b.tail_frames()
                   && a.practical_tail_frames() == b.practical_tail_frames()
                   && same_bytes(a.numbers().nominal_latency, b.numbers().nominal_latency)
                   && same_bytes(a.numbers().latency_deviation, b.numbers().latency_deviation)
                   && same_bytes(a.numbers().flush_residue, b.numbers().flush_residue);
        };
        const auto check_it = [&](const auto& d, svf_response) {
            using design_t       = std::remove_cv_t<std::remove_reference_t<decltype(d)>>;
            const design_t again = design_t::from_table(d.rows(), d.numbers(), d.ramp_frames());
            EXPECT_TRUE(same(d, again));
        };
        over_the_grid<sample>({0.0003, 0.01, 0.3, 0.4999}, check_it);
        const auto ramped = made2<sample>(spec<sample>(svf_response::peak, 0.02, 1.0, 0.0, 0.0, 0.3, 480));
        EXPECT_TRUE(same(ramped, (catenae::svf_design<sample, 2>::from_table(ramped.rows(), ramped.numbers(),
                                                                             ramped.ramp_frames()))));
        // A table is a constant: the design of a literal row.
        using design_t              = catenae::svf_design<sample, 1>;
        constexpr design_t constant = design_t::from_table(
            {{{sample(0.5), sample(1.0), sample(0.0), sample(0.0), sample(1.0)}}}, {1.0f, 0.5f, 100, 20, 1e-30f}, 64);
        static_assert(constant.ramp_frames() == 64, "its ramp");
        static_assert(constant.tail_frames() == 100, "its author's numbers");
        static_assert(constant.derived()[0][0] > sample(0.5) && constant.derived()[0][0] < sample(0.6),
                      "a1 is derived");
        EXPECT_EQ(constant.rows()[0][0], sample(0.5));
        // A copy with another ramp is the design otherwise.
        constexpr design_t slower = constant.with_ramp_frames(4800);
        static_assert(slower.ramp_frames() == 4800, "the new ramp");
        EXPECT_TRUE(same_bytes(slower.rows(), constant.rows()));
    }

    // examples/filter_sweep.h's two ends of the sweep, constants: from from_spec() on the hosted Linux
    // leg, bit for bit; within a float ulp of from_spec() wherever another libm rounds tanf otherwise,
    // and their numbers, which follow g, as near.
    //
    // @relation(CAT-SVF-DESIGN-020, scope=function)
    TEST(svf_design, TheSweepTablesAreWhatMakeGives) {
        const auto ulp_apart = [](float a, float b) {
            return b >= std::nextafter(a, -std::numeric_limits<float>::infinity())
                   && b <= std::nextafter(a, std::numeric_limits<float>::infinity());
        };
        const auto near = [](float a, float b) {
            return std::fabs(static_cast<double>(a) - static_cast<double>(b))
                   <= 1e-3 * std::fabs(static_cast<double>(a));
        };
        // A tail is a count of frames: an ulp of g can move it by one.
        const auto near_frames = [](std::size_t a, std::size_t b) {
            const double apart = std::fabs(static_cast<double>(a) - static_cast<double>(b));
            return apart <= 1.0 || apart <= 1e-3 * static_cast<double>(a);
        };
        const auto low  = example::sweep_design_t::from_spec(example::sweep_spec);
        const auto high = example::sweep_design_t::from_spec(example::sweep_spec.with_frequency(8000.0f / 48000.0f));
        ASSERT_TRUE(low.has_value() && high.has_value());
        for (const auto& [table, made] :
             {std::make_pair(example::sweep_low, *low), std::make_pair(example::sweep_high, *high)}) {
            for (std::size_t j = 0; j < 5; ++j) {
                EXPECT_TRUE(ulp_apart(made.rows()[0][j], table.rows()[0][j]))
                    << j << ": " << made.rows()[0][j] << " and the table's " << table.rows()[0][j];
            }
            EXPECT_EQ(table.ramp_frames(), made.ramp_frames());
            const auto& rom = table.numbers();
            const auto& now = made.numbers();
            EXPECT_TRUE(near(rom.nominal_latency, now.nominal_latency)) << now.nominal_latency;
            EXPECT_TRUE(near(rom.latency_deviation, now.latency_deviation)) << now.latency_deviation;
            EXPECT_TRUE(near_frames(rom.tail_frames, now.tail_frames)) << now.tail_frames;
            EXPECT_TRUE(near_frames(rom.practical_tail_frames, now.practical_tail_frames)) << now.practical_tail_frames;
            EXPECT_TRUE(near(rom.flush_residue, now.flush_residue)) << now.flush_residue;
        }
    }

    // from_table() refuses what from_spec() would: a word that is not finite, a g or a k outside its
    // bounds, numbers that are not finite and a ramp past 2^24 frames; and the damping's check
    // refuses words that are not damped as their row asks.
    //
    // @relation(CAT-SVF-DESIGN-021, scope=function)
    TYPED_TEST(svf_design_formats, FromTableRefusesWhatMakeWould) {
        using sample                    = TypeParam;
        using design_t                  = catenae::svf_design<sample, 2>;
        using table                     = typename design_t::table_type;
        constexpr sample           nan  = std::numeric_limits<sample>::quiet_NaN();
        constexpr sample           inf  = std::numeric_limits<sample>::infinity();
        const table                good = {{{sample(0.5), sample(1.0), sample(0.0), sample(0.0), sample(1.0)},
                                            {sample(0.5), sample(0.5), sample(1.0), sample(-0.5), sample(-1.0)}}};
        const catenae::svf_numbers n    = {1.0f, 0.5f, 100, 20, 1e-30f};
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(design_t::from_table(good, n, 16777216)));
        const auto with = [&](std::size_t section, std::size_t word, sample value) -> table {
            table t          = good;
            t[section][word] = value;
            return t;
        };
        for (std::size_t word = 0; word < 5; ++word) {
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                                 static_cast<void>(design_t::from_table(with(1, word, nan), n)));
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                                 static_cast<void>(design_t::from_table(with(0, word, inf), n)));
        }
        // g: 0, below its least and above its greatest.
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(with(0, 0, sample(0)), n)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(with(1, 0, sample(-0.5)), n)));
        CATENAE_EXPECT_CHECK(
            catenae::check::table_rejected,
            static_cast<void>(design_t::from_table(with(0, 0, catenae::detail::k_svf_g_low<sample> / sample(2)), n)));
        CATENAE_EXPECT_CHECK(
            catenae::check::table_rejected,
            static_cast<void>(design_t::from_table(with(1, 0, catenae::detail::k_svf_g_high<sample> * sample(2)), n)));
        // k: 0 (no damping at all), below 1/100 and above 16.
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(with(1, 1, sample(0)), n)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(with(0, 1, sample(0.009)), n)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(with(1, 1, sample(16.5)), n)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(with(1, 1, sample(-1)), n)));
        // The numbers and the ramp.
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(
                                 good, {std::numeric_limits<float>::quiet_NaN(), 0.5f, 100, 20, 0.0f})));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(
                                 good, {1.0f, std::numeric_limits<float>::infinity(), 100, 20, 0.0f})));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(
                                 good, {1.0f, 0.5f, 100, 20, std::numeric_limits<float>::quiet_NaN()})));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(good, n, 16777217)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(good, n).with_ramp_frames(16777217)));
        // The damping: words a rounding has put on or past the circle, or far from their row's.
        const sample                g     = sample(0.001);
        const sample                k     = sample(0.01);
        const std::array<sample, 2> words = catenae::detail::svf_derived(g, k);
        EXPECT_TRUE(catenae::detail::svf_damped(g, k, words[0], words[1]));
        EXPECT_FALSE(catenae::detail::svf_damped(g, k, sample(1), words[1]));              // a1 rounded to 1: it grows
        EXPECT_FALSE(catenae::detail::svf_damped(g, k, words[0], words[1] * sample(0.5))); // not this row's a2
        EXPECT_FALSE(catenae::detail::svf_damped(g, k * sample(2), words[0], words[1]));   // half the damping asked
        EXPECT_FALSE(catenae::detail::svf_damped(g, k, nan, words[1]));
    }

    /// The deviation a design states whose table states this one: two damped sections in float, and
    /// one in q31.
    float table_states(float deviation) noexcept {
        using design = catenae::svf_design<float, 2>;
        return design::from_table(
                   design::table_type{{{0.5f, 1.0f, 0.0f, 0.0f, 1.0f}, {0.5f, 0.5f, 1.0f, -0.5f, -1.0f}}},
                   {1.0f, deviation, 100, 20, 1e-30f})
            .latency()
            .deviation;
    }

    float fixed_table_states(float deviation) noexcept {
        using design    = catenae::svf_design<catenae::q31, 1>;
        const auto made = design::from_spec(
            catenae::svf_spec<catenae::q31>{}.with_response(svf_response::lowpass).with_frequency(0.05f));
        return design::from_table(made->rows(), {1.0f, deviation, 100, 20, 0.0f}).latency().deviation;
    }

    // A deviation that is not finite or is below 0 is refused, and one that is neither is stated, as
    // given above 0 and as 0 at -0, with the thread's flush-to-zero bits set and clear.
    //
    // @relation(CAT-SVF-DESIGN-021, scope=function)
    TEST(svf_table_deviation, IsCheckedAlikeWhateverTheFlushToZero) {
        using fixed = catenae::svf_design<catenae::q31, 1>;
        ASSERT_TRUE(fixed::from_spec(
                        catenae::svf_spec<catenae::q31>{}.with_response(svf_response::lowpass).with_frequency(0.05f))
                        .has_value());
        stated_bound_support::expect_checked_alike(&table_states);
        stated_bound_support::expect_checked_alike(&fixed_table_states);
        // In a constant the same: -0 is stated as 0, and a subnormal above 0 as given.
        using design                       = catenae::svf_design<float, 1>;
        constexpr float              tiny  = std::numeric_limits<float>::denorm_min();
        constexpr design::table_type rows  = {{{0.5f, 1.0f, 0.0f, 0.0f, 1.0f}}};
        constexpr design             below = design::from_table(rows, {1.0f, -0.0f, 100, 20, 1e-30f});
        constexpr design             above = design::from_table(rows, {1.0f, tiny, 100, 20, 1e-30f});
        EXPECT_EQ(stated_bound_support::bits_of(below.latency().deviation), stated_bound_support::k_zero);
        EXPECT_EQ(stated_bound_support::bits_of(above.latency().deviation), stated_bound_support::k_least);
    }

    // A subnormal deviation is read by its bits: one below 0 is refused and one above 0 is stated as
    // given, whether or not the thread that makes the design flushes subnormals to zero.
    //
    // @relation(CAT-SVF-DESIGN-032, scope=function)
    TEST(svf_table_deviation, ASubnormalOneIsReadByItsBits) {
        stated_bound_support::expect_a_subnormal_is_read_by_its_bits(&table_states);
        stated_bound_support::expect_a_subnormal_is_read_by_its_bits(&fixed_table_states);
    }

    // The spec is an aggregate with a constexpr setter for each member, and the design is
    // trivially copyable, with a setter for the one member a caller may change.
    //
    // @relation(CAT-SVF-DESIGN-024, scope=function)
    TEST(svf_design, TheSpecAndTheDesignHaveTheirSetters) {
        using spec_t = catenae::svf_spec<float>;
        static_assert(std::is_aggregate<spec_t>::value && std::is_trivially_copyable<spec_t>::value, "an aggregate");
        static_assert(std::is_aggregate<catenae::svf_spec<double>>::value, "in double too");
        static_assert(std::is_trivially_copyable<catenae::svf_design<float, 4>>::value, "a constant");
        static_assert(std::is_trivially_copyable<catenae::svf_design<double, 1>>::value, "a constant");
        static_assert(std::is_trivially_copyable<catenae::svf_design<catenae::q31, 2>>::value, "a constant");
        static_assert(!std::is_default_constructible<catenae::svf_design<float, 1>>::value, "made, not declared");
        static_assert(std::is_aggregate<catenae::svf_numbers>::value, "plain numbers");
        constexpr spec_t s = spec_t{}
                                 .with_response(svf_response::bell)
                                 .with_frequency(0.125f)
                                 .with_q(2.0f)
                                 .with_resonance(0.25f)
                                 .with_position(0.75f)
                                 .with_gain_db(-6.0f)
                                 .with_ramp_frames(480);
        static_assert(s.response == svf_response::bell && is(s.frequency, 0.125f) && is(s.q, 2.0f)
                          && is(s.resonance, 0.25f) && is(s.position, 0.75f) && is(s.gain_db, -6.0f)
                          && s.ramp_frames == 480,
                      "each member by its name");
        EXPECT_TRUE(catenae::svf_design<float>::from_spec(s).has_value());
        static_assert(catenae::svf_design<float, 2>::sections == 2, "its count");
    }

    /// The settled value of a step of `level` through a design's stage, in dB re the step.
    template <typename S, std::size_t Sections>
    double settled_db(const catenae::svf_design<S, Sections>& d, double f, double level) {
        const auto                frames = static_cast<std::size_t>(40.0 / std::min(f, 0.5 - f));
        const std::vector<double> out    = through(d, std::vector<double>(frames, level));
        double                    mean   = 0.0;
        for (std::size_t n = frames - frames / 8; n < frames; ++n) {
            mean += out[n];
        }
        mean /= static_cast<double>(frames / 8);
        return 20.0 * std::log10(std::fabs(mean) / level);
    }

    /// The gain in dB and the SNR of a tone at the corner through a design's stage, by a fit.
    template <typename S, std::size_t Sections>
    catenae_test::analysis::sine_fit tone_at_the_corner(const catenae::svf_design<S, Sections>& d, double f) {
        const double        slow   = std::min(f, 0.5 - f);
        const auto          settle = static_cast<std::size_t>(40.0 / slow);
        const auto          fitted = static_cast<std::size_t>(8.0 / slow);
        std::vector<double> in(settle + fitted);
        for (std::size_t n = 0; n < in.size(); ++n) {
            in[n] = 0.5 * std::sin(2.0 * pi * f * static_cast<double>(n));
        }
        const std::vector<double> out = through(d, in);
        const std::vector<double> tail(out.begin() + static_cast<std::ptrdiff_t>(settle), out.end());
        return catenae_test::analysis::fit_sine(tail, f);
    }

    // The frequency bounds are what this prints: at each, a low-pass settles on a step and is
    // half power at its corner, the tone clean.
    //
    // @relation(CAT-SVF-DESIGN-025, scope=function)
    TYPED_TEST(svf_design_formats, TheFrequencyBoundsAreWhatTheirTestsPrint) {
        using sample = TypeParam;
        static_assert(is(catenae::svf_min_frequency<float>, 1e-4f) && is(catenae::svf_max_frequency<float>, 0.4999f),
                      "float's");
        static_assert(is(catenae::svf_min_frequency<double>, 1e-5) && is(catenae::svf_max_frequency<double>, 0.49999),
                      "double's");
        static_assert(is(catenae::svf_max_frequency<catenae::q31>, 0.49f), "the fixed formats'");
#if defined(CATENAE_TEST_EMULATED)
        // A corner at a bound is 40 / min(f, 0.5 - f) frames to settle and a fifth as many more
        // to fit, held whole: at the highest 480,000 in float and 4.8 million in double, at the
        // lowest more, past a bare-metal image's heap. The hosted legs run them.
        const std::vector<double> bounds = {};
#else
        const std::vector<double> bounds = {static_cast<double>(catenae::svf_min_frequency<sample>),
                                            static_cast<double>(catenae::svf_max_frequency<sample>)};
#endif
        // The requirement's figures at the lowest and the highest bound, each to its last digit:
        // in float the step's 0.00051 dB at worst and the tone's SNR, in double the SNR.
        const std::array<double, 2> quoted_snr =
            is_double<sample> ? std::array<double, 2>{274.3, 182.3} : std::array<double, 2>{122.1, 75.4};
        double      settled_worst = 0.0;
        std::size_t i             = 0;
        for (const double f : bounds) {
            const auto d = made<sample>(spec<sample>(svf_response::lowpass, f));
            // The corner the design was made at is the one its type holds.
            const auto at      = static_cast<double>(static_cast<typename catenae::svf_spec<sample>::real>(f));
            double     settled = 0.0;
            for (const double level : {1.0, 1e-2, 1e-4}) {
                settled = std::max(settled, std::fabs(settled_db(d, at, level)));
            }
            const catenae_test::analysis::sine_fit fit  = tone_at_the_corner(d, at);
            const double                           gain = 20.0 * std::log10(fit.amplitude / 0.5);
            const double                           snr  = catenae_test::analysis::snr_db(fit);
            std::printf("%s, a low-pass at %.5g of the rate: a step of 0, -40 and -80 dBFS settles within %.5f dB; a "
                        "tone at the corner is %.4f dB, its SNR %.1f dB\n",
                        is_double<sample> ? "double" : "float", at, settled, gain, snr);
            EXPECT_LE(settled, is_double<sample> ? 1e-9 : 0.000515);
            EXPECT_NEAR(gain, is_double<sample> ? -3.0103 : -3.01, is_double<sample> ? 0.00005 : 0.005);
            EXPECT_GE(snr, is_double<sample> ? 150.0 : 60.0);
            EXPECT_NEAR(snr, quoted_snr[i], 0.05) << at;
            settled_worst = std::max(settled_worst, settled);
            ++i;
        }
        if (!bounds.empty() && !is_double<sample>) {
            EXPECT_NEAR(settled_worst, 0.00051, 0.000005);
        }
        static_cast<void>(quoted_snr);
    }

} // namespace
