/// @file test_biquad_rows.cpp
/// @brief A caller's own biquad sections (include/catenae/biquad_rows.h): what is made of them, what is
/// refused, the round trip with the designers, and the stages.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/biquad_rows.h"
#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/latency_band.h"
#include "catenae/loudness_design.h"
#include "catenae/ramped_biquad.h"
#include "catenae/response.h"
#include "catenae_test/floating_point.h"
#include "rows_support.h"
#include "stated_bound_support.h"

namespace {

    using catenae::biquad;
    using catenae::biquad_design;
    using catenae::biquad_response;
    using catenae::biquad_rows;
    using catenae::biquad_spec;
    using catenae::latency_band;
    using catenae::min_frequency;
    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using catenae::stage_latency;
    using catenae::status;
    using rows_support::expect_same_numbers;
    using rows_support::k_pi;

    constexpr double k_nan      = std::numeric_limits<double>::quiet_NaN();
    constexpr double k_infinity = std::numeric_limits<double>::infinity();

    using words = std::array<double, 5>;

    // A low-pass at 0.05, Q 1, in double: an ordinary row.
    constexpr words k_lowpass{0.02141905116902, 0.04283810233803, 0.02141905116902, -1.64745998107698,
                              0.73313618575305};

    template <typename S>
    bool is_status(const biquad_rows<1>& rows, status expected) {
        const auto made = biquad_design<S>::from_rows(rows);
        return !made && made.error() == expected;
    }

    /// A response's reference and band, as its designer reads it.
    biquad_rows<1> rows_as_designed(const biquad_spec& spec, const words& exact) {
        biquad_rows<1> rows{};
        rows.rows = {exact};
        rows.band = latency_band::passband;
        switch (spec.response) {
        case biquad_response::highpass:
            rows.reference_frequency = 0.5;
            break;
        case biquad_response::bandpass_skirt:
        case biquad_response::bandpass_peak:
            rows.reference_frequency = spec.frequency;
            break;
        case biquad_response::allpass:
        case biquad_response::peaking:
        case biquad_response::low_shelf:
        case biquad_response::high_shelf:
            rows.band = latency_band::everywhere;
            break;
        case biquad_response::lowpass:
        case biquad_response::notch:
            break;
        }
        return rows;
    }

    // @relation(CAT-LATENCY-BAND-001, scope=function)
    TEST(latency_band, EverywhereIsItsZeroAndTheRowsDefault) {
        static_assert(std::is_same<std::underlying_type_t<latency_band>, std::uint8_t>::value, "an unsigned byte");
        static_assert(latency_band{} == latency_band::everywhere, "its zero");
        static_assert(static_cast<int>(latency_band::passband) == 1, "the other");
        static_assert(!std::is_convertible<latency_band, int>::value, "scoped");
        static_assert(biquad_rows<3>{}.band == latency_band::everywhere, "a biquad's rows");
        static_assert(catenae::svf_rows<float, 2>{}.band == latency_band::everywhere, "a state-variable filter's");
    }

    template <typename S>
    class biquad_rows_of : public ::testing::Test {};

    using formats = ::testing::Types<float, double, q15, q31, q4_27>;
    TYPED_TEST_SUITE(biquad_rows_of, formats, );

    // @relation(CAT-BIQUAD-ROWS-001, scope=function)
    TYPED_TEST(biquad_rows_of, TheDefaultPassesItsInput) {
        using sample      = TypeParam;
        const auto design = biquad_design<sample, 3>::from_rows(biquad_rows<3>{});
        ASSERT_TRUE(design.has_value());
        constexpr bool fixed = catenae::format_traits<sample>::is_fixed_point;
        for (const auto& r : design->table()) {
            EXPECT_EQ(static_cast<double>(r[0]), fixed ? 1073741824.0 : 1.0);
            for (std::size_t j = 1; j < 5; ++j) {
                EXPECT_EQ(static_cast<double>(r[j]), 0.0);
            }
        }
        EXPECT_EQ(design->gain_shift(), 0);
        EXPECT_EQ(design->latency().nominal, 0.0f);
        EXPECT_EQ(design->latency().deviation, 0.0f);
    }

    // The words of a row and its gain shift are those the designer of the same section holds.
    // @relation(CAT-BIQUAD-ROWS-001, CAT-BIQUAD-ROWS-008, scope=function)
    TYPED_TEST(biquad_rows_of, ADesignersRowsGiveItsDesignBack) {
        using sample = TypeParam;
        int made     = 0;
        int refused  = 0;
        for (int response = 0; response < 9; ++response) {
            for (const double f : {1e-4, 1e-3, 0.0104, 0.05, 0.21, 0.25, 0.4, 0.499}) {
                for (const double q : {0.3, 0.70710678, 4.0, 30.0}) {
                    for (const double g : {-18.0, 9.0}) {
                        const biquad_spec spec{static_cast<biquad_response>(response), f, q, g};
                        const auto        exact  = biquad_design<double>::from_spec(spec);
                        const auto        wanted = biquad_design<sample>::from_spec(spec);
                        if (!wanted || !exact) {
                            continue;
                        }
                        ++made;
                        const auto back = biquad_design<sample>::from_rows(rows_as_designed(spec, exact->table()[0]));
                        if (!back) {
                            // A shelf whose poles' corner is past the format's end, and nothing else.
                            ++refused;
                            EXPECT_EQ(back.error(), status::out_of_range);
                            EXPECT_TRUE(spec.response == biquad_response::low_shelf
                                        || spec.response == biquad_response::high_shelf)
                                << response << " " << f << " " << q << " " << g;
                            continue;
                        }
                        EXPECT_EQ(back->table(), wanted->table()) << response << " " << f << " " << q << " " << g;
                        EXPECT_EQ(back->gain_shift(), wanted->gain_shift());
                        expect_same_numbers(*back, *wanted);
                    }
                }
            }
        }
        EXPECT_GT(made, 250);
        EXPECT_LT(refused, 20);
    }

    // @relation(CAT-BIQUAD-ROWS-008, scope=function)
    TYPED_TEST(biquad_rows_of, AButterworthsAndTheKWeightingsRowsComeBack) {
        using sample = TypeParam;
        int orders   = 0;
        for (const double f : {0.01, 0.03, 0.2, 0.41}) {
            const auto wanted = catenae::butterworth_design<sample, 8>::from_spec({f});
            const auto exact  = catenae::butterworth_design<double, 8>::from_spec({f});
            ASSERT_TRUE(exact.has_value());
            if (!wanted) {
                continue; // q15's sections do not hold every corner
            }
            ++orders;
            const biquad_design<sample, 4>& design = *wanted;
            const auto                      back   = biquad_design<sample, 4>::from_rows(
                biquad_rows<4>{}.with_rows(exact->table()).with_band(latency_band::passband));
            ASSERT_TRUE(back.has_value()) << f;
            EXPECT_EQ(back->table(), design.table());
            expect_same_numbers(*back, design);
        }
        EXPECT_GE(orders, 3);
        for (const double rate : {44100.0, 48000.0}) {
            const auto wanted = catenae::k_weighting_design<sample>::from_spec(catenae::loudness_spec{rate});
            const auto exact  = catenae::k_weighting_design<double>::from_spec(catenae::loudness_spec{rate});
            ASSERT_TRUE(exact.has_value());
            ASSERT_EQ(wanted.has_value(), !(std::is_same<sample, q15>::value)); // whose sections do not hold 38 Hz
            if (!wanted) {
                continue;
            }
            const biquad_design<sample, 2>& design = *wanted;
            const auto                      back =
                biquad_design<sample, 2>::from_rows({exact->table(), 997.0 / rate, latency_band::passband});
            ASSERT_TRUE(back.has_value()) << rate;
            EXPECT_EQ(back->table(), design.table());
            expect_same_numbers(*back, design);
        }
    }

    // @relation(CAT-BIQUAD-ROWS-002, scope=function)
    TYPED_TEST(biquad_rows_of, TheNominalIsTheReadingAtTheReference) {
        using sample = TypeParam;
        for (const double reference : {0.0, 0.013, 0.05, 0.31}) {
            const auto design = biquad_design<sample>::from_rows(biquad_rows<1>{{{k_lowpass}}, reference});
            ASSERT_TRUE(design.has_value());
            EXPECT_EQ(design->latency().nominal, static_cast<float>(catenae::group_delay_at(*design, reference)));
        }
    }

    // The passband of a cut leaves out its own centre, where its delay departs the furthest; everywhere holds it.
    // @relation(CAT-BIQUAD-ROWS-002, CAT-ROWS-SCAN-001, scope=function)
    TYPED_TEST(biquad_rows_of, TheBandIsWhatTheDeviationIsReadOver) {
        using sample      = TypeParam;
        const auto cut    = biquad_design<double>::from_spec({biquad_response::peaking, 0.05, 2.0, -12.0});
        const auto banded = biquad_design<sample>::from_rows({cut->table(), 0.0, latency_band::passband});
        const auto every  = biquad_design<sample>::from_rows({cut->table()});
        ASSERT_TRUE(banded.has_value() && every.has_value());
        const std::vector<double> xs      = rows_support::octave_tangents(96);
        const double              nominal = static_cast<double>(every->latency().nominal);
        const double              within  = rows_support::dense_deviation(*banded, nominal, 0.4921875, xs);
        const double              whole   = rows_support::dense_deviation(*every, nominal, 1e-12, xs);
        EXPECT_GT(whole, 1.5 * within);
        EXPECT_NEAR(static_cast<double>(banded->latency().deviation), within, 0.01 * within);
        EXPECT_NEAR(static_cast<double>(every->latency().deviation), whole, 0.03 * whole);
    }

    // @relation(CAT-BIQUAD-ROWS-003, scope=function)
    TYPED_TEST(biquad_rows_of, AStatedLatencyIsTheCallers) {
        using sample    = TypeParam;
        const auto read = biquad_design<sample>::from_rows(biquad_rows<1>{{{k_lowpass}}});
        ASSERT_TRUE(read.has_value());
        // The reference and the band are not looked at, whatever they hold.
        const biquad_rows<1> rows{{{k_lowpass}}, k_nan, static_cast<latency_band>(7)};
        const auto           stated = biquad_design<sample>::from_rows(rows, stage_latency{-3.25f, 1.5f});
        ASSERT_TRUE(stated.has_value());
        EXPECT_EQ(stated->latency().nominal, -3.25f);
        EXPECT_EQ(stated->latency().deviation, 1.5f);
        EXPECT_EQ(stated->table(), read->table());
        EXPECT_EQ(stated->tail_frames(), read->tail_frames());
        EXPECT_EQ(stated->practical_tail_frames(), read->practical_tail_frames());
        EXPECT_EQ(stated->flush_residue(), read->flush_residue());
        const auto zero = biquad_design<sample>::from_rows(rows, stage_latency{2.0f, -0.0f});
        ASSERT_TRUE(zero.has_value());
        EXPECT_EQ(rows_support::bits_of(zero->latency().deviation), 0U);
    }

    // A deviation below 0 is refused by its bits under either setting of the thread.
    // @relation(CAT-BIQUAD-ROWS-003, CAT-BIQUAD-ROWS-005, scope=function)
    TEST(biquad_rows, AStatedDeviationBelowZeroIsRefusedByItsBits) {
        namespace sb = stated_bound_support;
        for (const bool flushed : {false, true}) {
            const catenae_test::flush_to_zero_scope scope(flushed);
            const biquad_rows<1>                    rows{{{k_lowpass}}};
            for (const std::uint32_t below :
                 {sb::k_below | sb::k_least, sb::k_below | sb::k_normal, std::uint32_t{0xBF800000U}}) {
                const auto made = biquad_design<float>::from_rows(rows, stage_latency{1.0f, sb::of_bits(below)});
                EXPECT_FALSE(made.has_value());
                EXPECT_EQ(made.error(), status::out_of_range);
            }
            const auto least = biquad_design<float>::from_rows(rows, stage_latency{1.0f, sb::of_bits(sb::k_least)});
            ASSERT_TRUE(least.has_value());
            EXPECT_EQ(sb::bits_of(least->latency().deviation), sb::k_least);
        }
    }

    // @relation(CAT-BIQUAD-ROWS-004, scope=function)
    TYPED_TEST(biquad_rows_of, ANumberNotFiniteIsInvalidWhateverElseIsWrong) {
        using sample = TypeParam;
        for (const double x : {k_nan, k_infinity, -k_infinity}) {
            for (std::size_t j = 0; j < 5; ++j) {
                words r = k_lowpass;
                r[j]    = x;
                EXPECT_TRUE(is_status<sample>({{{r}}}, status::invalid_argument)) << j;
                EXPECT_TRUE(is_status<sample>({{{r}}, 2.0}, status::invalid_argument)) << j;
            }
            EXPECT_TRUE(is_status<sample>({{{k_lowpass}}, x}, status::invalid_argument));
            // A pole outside the circle beside a reference that is no number: the first status is its.
            EXPECT_TRUE(is_status<sample>({{{{1.0, 0.0, 0.0, 0.0, 2.0}}}, x}, status::invalid_argument));
            const auto wide = static_cast<float>(x);
            EXPECT_EQ((biquad_design<sample>::from_rows({{{k_lowpass}}}, {wide, 0.0f}).error()),
                      status::invalid_argument);
            EXPECT_EQ((biquad_design<sample>::from_rows({{{k_lowpass}}}, {0.0f, wide}).error()),
                      status::invalid_argument);
        }
        EXPECT_TRUE(is_status<sample>({{{k_lowpass}}, 0.0, static_cast<latency_band>(2)}, status::invalid_argument));
    }

    // @relation(CAT-BIQUAD-ROWS-005, scope=function)
    TYPED_TEST(biquad_rows_of, WhatIsNoStagesIsOutOfRange) {
        using sample = TypeParam;
        EXPECT_TRUE(is_status<sample>({{{k_lowpass}}, -0.001}, status::out_of_range));
        EXPECT_TRUE(is_status<sample>({{{k_lowpass}}, 0.5001}, status::out_of_range));
        for (const words& r :
             {words{1.0, 0.0, 0.0, 0.0, 1.0}, words{1.0, 0.0, 0.0, -2.0, 1.0}, words{1.0, 0.0, 0.0, 0.0, 1.5},
              words{1.0, 0.0, 0.0, -1.0, 0.0}, words{1.0, 0.0, 0.0, 1.9, 0.5}, words{1.0, 0.0, 0.0, 0.0, -1.0}}) {
            EXPECT_TRUE(is_status<sample>({{{r}}}, status::out_of_range)) << r[3] << " " << r[4];
        }
        // What fixed point's joints do not hold, and a floating format does.
        constexpr bool fixed = catenae::format_traits<sample>::is_fixed_point;
        const auto     bell  = biquad_design<double>::from_spec({biquad_response::peaking, 0.1, 1.0, 40.0});
        ASSERT_TRUE(bell.has_value());
        for (const words& r :
             {words{5.0, 0.0, 0.0, 0.0, 0.0}, bell->table()[0], words{1.0, 0.0, 0.0, 0.0, -0.998001}}) {
            const auto made = biquad_design<sample>::from_rows({{{r}}});
            EXPECT_EQ(made.has_value(), !fixed) << r[0];
        }
    }

    // @relation(CAT-BIQUAD-ROWS-005, scope=function)
    TYPED_TEST(biquad_rows_of, ACornerIsHeldToTheFormatsLowest) {
        using sample         = TypeParam;
        const auto with_pole = [](double f, double q) {
            // A pair of poles at f and Q by the bilinear transform, over a numerator of 1.
            const double al = 0.5 * std::sin(2.0 * k_pi * f) / q;
            return words{1.0, 0.0, 0.0, -2.0 * std::cos(2.0 * k_pi * f) / (1.0 + al), (1.0 - al) / (1.0 + al)};
        };
        const double low = min_frequency<sample>;
        for (const double f : {0.9 * low, 0.998 * low, 0.5 - 0.998 * low, 0.5 - 0.9 * low}) {
            EXPECT_TRUE(is_status<sample>({{{with_pole(f, 0.7)}}}, status::out_of_range)) << f;
            // Ahead of or behind a row in range, the same.
            const auto pair = biquad_design<sample, 2>::from_rows({{{k_lowpass, with_pole(f, 0.7)}}});
            EXPECT_FALSE(pair.has_value());
        }
        if constexpr (!catenae::format_traits<sample>::is_fixed_point) {
            for (const double f : {1.001 * low, 0.5 - 1.001 * low}) {
                EXPECT_TRUE(biquad_design<sample>::from_rows({{{with_pole(f, 0.7)}}}).has_value()) << f;
            }
        }
        // Rows with no pole have no corner.
        EXPECT_TRUE(biquad_design<sample>::from_rows({{{{0.25, 0.5, 0.25, 0.0, 0.0}}}}).has_value());
    }

    // Numerators that multiply to 1e50, each counted as 1 or more, one of them or eight.
    // @relation(CAT-BIQUAD-ROWS-005, scope=function)
    TEST(biquad_rows, NumeratorsPastWhatASearchHoldsAreRefused) {
        const auto of = [](double b) { return words{b, 0.0, 0.0, 0.0, 0.25}; };
        EXPECT_TRUE(is_status<double>({{{of(1.001e50)}}}, status::out_of_range));
        EXPECT_TRUE((biquad_design<double>::from_rows({{{of(0.999e50)}}}).has_value()));
        EXPECT_FALSE((biquad_design<double, 2>::from_rows({{{of(1e26), of(-1e25)}}}).has_value()));
        EXPECT_TRUE((biquad_design<double, 2>::from_rows({{{of(1e26), of(-1e23)}}}).has_value()));
        EXPECT_TRUE((biquad_design<double, 3>::from_rows({{{of(1e26), of(1e-9), of(1e23)}}}).has_value()));
        EXPECT_TRUE(is_status<float>({{{of(1e39)}}}, status::out_of_range)); // no float holds it
    }

    // Under that product the searches end and hold the slowest pole's own decay, whatever the order.
    // @relation(CAT-BIQUAD-ROWS-005, CAT-BIQUAD-ROWS-006, scope=function)
    TEST(biquad_rows, LoudRowsTailsHoldTheSlowestPolesDecay) {
        for (const double gap : {1e-2, 1e-4, 1e-6}) {
            for (const bool first : {false, true}) {
                biquad_rows<8> rows{};
                for (std::size_t s = 0; s < 8; ++s) {
                    const double radius = s == (first ? 0U : 7U) ? 1.0 - gap : 0.5;
                    rows.rows[s]        = {1.7e6, 0.0, 0.0, -2.0 * radius * std::cos(0.4), radius * radius};
                }
                const auto design = biquad_design<double, 8>::from_rows(rows);
                ASSERT_TRUE(design.has_value()) << gap;
                const double decay = -std::log1p(-gap);
                EXPECT_GE(static_cast<double>(design->practical_tail_frames()) * decay, 13.8155) << gap; // 120 dB
                EXPECT_GE(static_cast<double>(design->tail_frames()) * decay, 1418.0) << gap;
            }
        }
    }

    // Zeros pass nothing: the words' poles give the latency, everywhere. Ahead of a section or after it they have
    // no level to scale by.
    // @relation(CAT-BIQUAD-ROWS-005, scope=function)
    TYPED_TEST(biquad_rows_of, ANumeratorOfZerosIsMade) {
        using sample       = TypeParam;
        const words r      = {0.0, 0.0, 0.0, k_lowpass[3], k_lowpass[4]};
        const auto  design = biquad_design<sample>::from_rows({{{r}}});
        ASSERT_TRUE(design.has_value());
        EXPECT_GT(design->latency().nominal, 1.0f);
        EXPECT_GT(design->tail_frames(), 10U);
        for (const auto& rows : {std::array<words, 2>{r, k_lowpass}, std::array<words, 2>{k_lowpass, r}}) {
            const auto two = biquad_design<sample, 2>::from_rows({rows});
            ASSERT_TRUE(two.has_value());
            EXPECT_GE(two->tail_frames(), design->tail_frames());
            EXPECT_EQ(two->table()[rows[0] == r ? 0 : 1][0], 0);
        }
    }

    // The level of the numerators is in neither number of the latency, though their powers multiply to 2^-1200.
    // @relation(CAT-BIQUAD-ROWS-002, scope=function)
    TEST(biquad_rows, TheNumeratorsLevelIsNotInTheLatency) {
        const words          other{0.3, 0.1, 0.05, -0.4, 0.3};
        const biquad_rows<2> rows{{{k_lowpass, other}}, 0.0, latency_band::passband};
        const auto           plain = biquad_design<double, 2>::from_rows(rows);
        ASSERT_TRUE(plain.has_value());
        for (const int level : {-300, -40, 40, 80}) {
            biquad_rows<2> moved = rows;
            for (words& r : moved.rows) {
                for (std::size_t j = 0; j < 3; ++j) {
                    r[j] = std::ldexp(r[j], level);
                }
            }
            const auto made = biquad_design<double, 2>::from_rows(moved);
            ASSERT_TRUE(made.has_value()) << level;
            EXPECT_EQ(made->latency().nominal, plain->latency().nominal) << level;
            EXPECT_EQ(made->latency().deviation, plain->latency().deviation) << level;
        }
    }

    // In fixed point a level taken out of one section and given to another is in no word: the joint between them is
    // scaled to its peak.
    // @relation(CAT-BIQUAD-ROWS-001, scope=function)
    TEST(biquad_rows, ALevelMovedBetweenSectionsIsInNoWord) {
        const words other{0.3, 0.1, 0.05, -0.4, 0.3};
        const auto  plain = biquad_design<q31, 2>::from_rows({{{k_lowpass, other}}});
        ASSERT_TRUE(plain.has_value());
        for (const int level : {-700, -40, 40, 700}) {
            biquad_rows<2> moved{{{k_lowpass, other}}};
            for (std::size_t j = 0; j < 3; ++j) {
                moved.rows[0][j] = std::ldexp(moved.rows[0][j], level);
                moved.rows[1][j] = std::ldexp(moved.rows[1][j], -level);
            }
            const auto made = biquad_design<q31, 2>::from_rows(moved);
            ASSERT_TRUE(made.has_value()) << level;
            EXPECT_EQ(made->table(), plain->table()) << level;
            expect_same_numbers(*made, *plain);
        }
    }

    // A delay past what a float holds is no latency; one stated is taken.
    // @relation(CAT-BIQUAD-ROWS-003, CAT-BIQUAD-ROWS-005, scope=function)
    TEST(biquad_rows, ALatencyPastAFloatIsRefusedAndAStatedOneIsMade) {
        const biquad_rows<1> rows{{{{1.0, -1.0, 1e-100, 0.0, 0.0}}}}; // about 1e100 frames at DC
        EXPECT_TRUE(is_status<double>(rows, status::out_of_range));
        EXPECT_TRUE((biquad_design<double>::from_rows(rows, stage_latency{0.5f, 0.5f}).has_value()));
    }

    // @relation(CAT-BIQUAD-ROWS-006, scope=function)
    TEST(biquad_rows, AResidueOfFullScaleIsRefused) {
        // The smallest normal a first section leaves, through a numerator of 1e37, is 256 of it and more.
        const words quiet{1.0, 0.0, 0.0, -0.5, 0.0};
        EXPECT_FALSE((biquad_design<float, 2>::from_rows({{{quiet, {1e37, 0.0, 0.0, -0.5, 0.0}}}}).has_value()));
        const auto made = biquad_design<float, 2>::from_rows({{{quiet, {1e32, 0.0, 0.0, -0.5, 0.0}}}});
        ASSERT_TRUE(made.has_value());
        EXPECT_LT(made->flush_residue(), 1.0f);
    }

    /// What a design of `rows` in S says: made, or its status.
    template <typename S, std::size_t K>
    bool is_out_of_range(const biquad_rows<K>& rows) {
        const auto made = biquad_design<S, K>::from_rows(rows);
        return !made && made.error() == status::out_of_range;
    }

    /// The largest gain of a design at a resonance: about `f`, a thousand points to an octave either side.
    template <typename Design>
    double gain_about(const Design& design, double f) {
        double most = 0.0;
        for (int i = -1000; i <= 1000; ++i) {
            const auto h = catenae::response_at(design, f * std::exp2(i / 1000.0));
            most         = std::fmax(most, std::hypot(h.re, h.im));
        }
        return most;
    }

    // Cascades whose rows peak under 4 at every joint and whose Q2.30 words, a narrow resonance at a low corner
    // among them, do not: at 23.59, at 4.037 with Qs of 36 and 11, and a last joint alone.
    // @relation(CAT-BIQUAD-ROWS-001, CAT-BIQUAD-ROWS-005, scope=function)
    TEST(biquad_rows, ACascadeWhoseWordsPeakPastAJointIsRefused) {
        const std::array<std::array<words, 2>, 3> cascades{
            {{{{0.99999997541317798, -1.9999993097751068, 0.99999997541317798, -1.9999993097751068,
                0.99999995082635607},
               {0.99999811146048823, -1.9999449915028775, 0.99999811146048823, -1.9999449915028775,
                0.99999622292097645}}},
             {{{1.6260474151388417e-07, 3.2520948302776835e-07, 1.6260474151388417e-07, -1.9999909788221877,
                0.99999162924115381},
               {8.5981374478649129e-06, 0, -8.5981374478649129e-06, -1.9999817891302596, 0.99998280372510429}}},
             {{{1.0000000130523037, -1.9999994160857066, 0.99999984634519001, -1.9999994160857066, 0.9999998593974937},
               {0.99955214943410486, -1.9988718411583901, 0.99955214943410486, -1.9988718411583901,
                0.99910429886820973}}}}};
        for (const auto& rows : cascades) {
            EXPECT_TRUE((is_out_of_range<q31, 2>({rows})));
            EXPECT_TRUE((is_out_of_range<q4_27, 2>({rows})));
            // With a section that passes its input after them, the same.
            EXPECT_TRUE((is_out_of_range<q31, 3>({{{rows[0], rows[1], {1.0, 0.0, 0.0, 0.0, 0.0}}}})));
        }
    }

    // A limit: one row is held as from_spec() holds its section, and a narrow one's words peak past 4.
    // @relation(CAT-BIQUAD-ROWS-008, CAT-BIQUAD-ROWS-013, scope=function)
    TEST(biquad_rows, OneNarrowSectionsWordsCanPeakPastAJoint) {
        const biquad_spec spec{biquad_response::notch, 1.01e-4, 2000.0, 0.0};
        const auto        exact  = biquad_design<double>::from_spec(spec);
        const auto        wanted = biquad_design<q31>::from_spec(spec);
        const auto        held   = biquad_design<q31>::from_rows(rows_as_designed(spec, exact->table()[0]));
        ASSERT_TRUE(wanted.has_value() && held.has_value());
        EXPECT_EQ(held->table(), wanted->table());
        expect_same_numbers(*held, *wanted);
        // Its resonance stands off its zeros by the rounding, over a hundredth of a semitone's width.
        double most = 0.0;
        for (int i = -4000; i <= 4000; ++i) {
            const auto h = catenae::response_at(*held, 1.00945782e-4 * (1.0 + 1e-6 * i));
            most         = std::fmax(most, std::hypot(h.re, h.im));
        }
        std::printf("a q31 notch at 1.01e-4, Q 2000: its words peak at %.3f\n", most);
        EXPECT_NEAR(most, 4.730, 0.005);
        EXPECT_NEAR(gain_about(*exact, 1.01e-4), 1.0, 1e-6);
    }

    // A numerator whose words are all zeros is another filter, a silent one; what the rows give as zeros is made.
    // @relation(CAT-BIQUAD-ROWS-005, scope=function)
    TYPED_TEST(biquad_rows_of, ANumeratorThatRoundsToZerosIsRefused) {
        using sample         = TypeParam;
        constexpr bool fixed = catenae::format_traits<sample>::is_fixed_point;
        // Half of Q2.30's last bit is 4.66e-10: under it, and over it. In float and double both are held.
        for (const double b : {4.6e-10, -4.6e-10, 1e-20}) {
            const auto made = biquad_design<sample>::from_rows({{{{b, 0.0, 0.0, 0.0, 0.25}}}});
            EXPECT_EQ(made.has_value(), !fixed) << b;
            EXPECT_TRUE(fixed || made);
        }
        EXPECT_TRUE(biquad_design<sample>::from_rows({{{{4.7e-10, 0.0, 0.0, 0.0, 0.25}}}}).has_value());
        EXPECT_TRUE(biquad_design<sample>::from_rows({{{{0.0, 0.0, 0.0, 0.0, 0.25}}}}).has_value());
        // And float's own least: 1e-50 is none of its numbers.
        EXPECT_EQ(biquad_design<sample>::from_rows({{{{1e-50, 0.0, 0.0, 0.0, 0.25}}}}).has_value(),
                  (std::is_same<sample, double>::value));
        // A low-pass whose peak of Q is scaled out ahead of a band-pass has words of under a half.
        biquad_rows<2> sharp{};
        sharp.rows = {biquad_design<double>::from_spec({biquad_response::lowpass, 1.01e-4, 500.0})->table()[0],
                      biquad_design<double>::from_spec({biquad_response::bandpass_peak, 5.05e-4, 500.0})->table()[0]};
        if (fixed && min_frequency<sample> < 1e-3) {
            EXPECT_TRUE((is_out_of_range<sample, 2>(sharp)));
        }
    }

    // A limit: a low-pass whose scaled numerator is a last bit or two, ahead of a band-pass.
    // @relation(CAT-BIQUAD-ROWS-010, scope=function)
    TEST(biquad_rows, AScaledNumeratorOfAFewBitsIsAnotherFilter) {
        const auto rows_at = [](double q) {
            biquad_rows<2> rows{};
            rows.rows = {biquad_design<double>::from_spec({biquad_response::lowpass, 1.01e-4, q})->table()[0],
                         biquad_design<double>::from_spec({biquad_response::bandpass_peak, 5.05e-4, q})->table()[0]};
            return rows;
        };
        const auto gains = [&rows_at](double q) {
            const auto h = catenae::response_at(*biquad_design<q31, 2>::from_rows(rows_at(q)), 1.01e-4);
            const auto w = catenae::response_at(*biquad_design<double, 2>::from_rows(rows_at(q)), 1.01e-4);
            return std::array<double, 2>{std::hypot(h.re, h.im), std::hypot(w.re, w.im)};
        };
        const auto sharp = gains(300.0);
        const auto blunt = gains(50.0);
        std::printf("a low-pass at 1.01e-4 ahead of a band-pass in q31, at the corner: Q 300 %.4f for %.4f, Q 50 %.4f "
                    "for %.4f\n",
                    sharp[0], sharp[1], blunt[0], blunt[1]);
        EXPECT_NEAR(sharp[0], 0.2680, 1e-3);
        EXPECT_NEAR(sharp[1], 0.2083, 1e-3);
        EXPECT_NEAR(blunt[0], 0.1925, 1e-3);
        EXPECT_NEAR(blunt[1], 0.2083, 1e-3);
        EXPECT_EQ((biquad_design<q31, 2>::from_rows(rows_at(300.0))->table()[0][0]), 0);
        EXPECT_EQ((biquad_design<q31, 2>::from_rows(rows_at(300.0))->table()[0][1]), 1);
    }

    // A limit: the millionth's floor leaves out what from_spec() reads of a response that wide.
    // @relation(CAT-BIQUAD-ROWS-008, CAT-BIQUAD-ROWS-012, scope=function)
    TEST(biquad_rows, AResponseWiderThanTheFloorHasAnotherDeviation) {
        struct wide {
            biquad_spec spec;
            bool        same;
        };
        const std::array<wide, 4> cases{{{{biquad_response::peaking, 0.001, 0.7, -110.0}, true},
                                         {{biquad_response::peaking, 0.001, 0.7, -122.5}, false},
                                         {{biquad_response::low_shelf, 0.001, 100.0, -10.0}, true},
                                         {{biquad_response::low_shelf, 0.001, 1000.0, -10.0}, false}}};
        for (const wide& c : cases) {
            const auto wanted = biquad_design<double>::from_spec(c.spec);
            ASSERT_TRUE(wanted.has_value());
            const auto back = biquad_design<double>::from_rows(rows_as_designed(c.spec, wanted->table()[0]));
            ASSERT_TRUE(back.has_value());
            EXPECT_EQ(back->table(), wanted->table());
            EXPECT_EQ(back->latency().nominal, wanted->latency().nominal);
            EXPECT_EQ(back->tail_frames(), wanted->tail_frames());
            EXPECT_EQ(back->practical_tail_frames(), wanted->practical_tail_frames());
            EXPECT_EQ(back->latency().deviation < wanted->latency().deviation, !c.same) << c.spec.gain_db;
            EXPECT_LE(back->latency().deviation, wanted->latency().deviation) << c.spec.gain_db;
        }
    }

    /// The last output, in full scales, of `count` all-passes at 0.02 and Q 0.7 in q15 on +-1 signed to add up there,
    /// and the double stage's.
    template <std::size_t Count, catenae::biquad_overflow Overflow>
    std::array<double, 2> matched_all_passes() {
        const auto         pass = biquad_design<double>::from_spec({biquad_response::allpass, 0.02, 0.7});
        biquad_rows<Count> rows{};
        rows.rows.fill(pass->table()[0]);
        const auto                                            wide = biquad<double, 1, Count>::from_rows(rows);
        const auto                                            held = biquad<q15, 1, Count, Overflow>::from_rows(rows);
        constexpr std::size_t                                 n    = 2000;
        std::vector<double>                                   x(n);
        std::vector<double>                                   h(n);
        std::vector<std::int16_t>                             in(n);
        std::vector<std::int16_t>                             out(n);
        rows_support::runner<biquad<double, 1, Count>>        first(*wide);
        rows_support::runner<biquad<double, 1, Count>>        second(*wide);
        rows_support::runner<biquad<q15, 1, Count, Overflow>> narrow(*held);
        x[0] = 1.0;
        first.run(x, h);
        for (std::size_t i = 0; i < n; ++i) {
            x[i]  = h[n - 1 - i] < 0.0 ? -1.0 : 1.0;
            in[i] = x[i] < 0.0 ? std::int16_t{-32767} : std::int16_t{32767};
        }
        second.run(x, h);
        narrow.run(in, out);
        return {static_cast<double>(out[n - 1]) / 32768.0, h[n - 1]};
    }

    // A limit: a cascade of all-passes peaks at 1 and its impulse response's sum grows with each.
    // @relation(CAT-BIQUAD-ROWS-014, scope=function)
    TEST(biquad_rows, AnInputMatchedToAllPassesPassesQ15sJoint) {
        using catenae::biquad_overflow;
        const auto one       = matched_all_passes<1, biquad_overflow::unchecked>();
        const auto two       = matched_all_passes<2, biquad_overflow::unchecked>();
        const auto eight     = matched_all_passes<8, biquad_overflow::unchecked>();
        const auto saturated = matched_all_passes<2, biquad_overflow::saturates>();
        std::printf(
            "all-passes at 0.02, Q 0.7, on the input matched to them: 1 asks for %.2f full scales, 2 for %.2f and "
            "8 for %.2f; q15's last output %.3f, %.3f and %.3f, saturating 2's %.3f\n",
            one[1], two[1], eight[1], one[0], two[0], eight[0], saturated[0]);
        EXPECT_NEAR(one[1], 3.37, 0.005);
        EXPECT_NEAR(two[1], 4.25, 0.005);
        EXPECT_NEAR(eight[1], 7.38, 0.005);
        EXPECT_GT(one[0], 0.999);
        EXPECT_LT(two[0], -0.999);
        EXPECT_GT(saturated[0], 0.999);
    }

    // Loud sections whose zeros stand on the poles ahead, where b1 - a1 b0 formed in double is its rounding: the
    // tails are those of the cascade's matrix in 113-bit arithmetic, 5,789,005 and 14,567,276 practical.
    // @relation(CAT-BIQUAD-ROWS-006, scope=function)
    TEST(biquad_rows, ALoudNumeratorBesideItsPolesIsInTheTail) {
        struct loud {
            std::array<words, 2> rows;
            double               practical;
            double               exact;
        };
        const std::array<loud, 2> cases{
            {{{{{4.6867900619154233e+23, 9.3735801238308466e+23, 4.6867900619154233e+23, -1.9999744418630683,
                 0.99997989535361531},
                {2.0914331301495309e+23, -4.1828127651171173e+23, 2.0913910405787004e+23, -1.9999744217583755,
                 0.99997987524907017}}},
              5789005.0,
              145764465.0},
             {{{{698284.33310395468, -1396566.2420049394, 698282.2550543797, -1.9999965283440353, 0.99999702406387136},
                {369766.44553158327, -739531.6062608785, 369765.34402985836, -1.9999965253680976,
                 0.99999702108793742}}},
              14567276.0,
              959703141.0}}};
        for (const loud& c : cases) {
            const auto made = biquad_design<double, 2>::from_rows({c.rows});
            ASSERT_TRUE(made.has_value());
            std::printf("a loud cascade: a practical tail of %llu frames and an exact one of %llu\n",
                        static_cast<unsigned long long>(made->practical_tail_frames()),
                        static_cast<unsigned long long>(made->tail_frames()));
            EXPECT_NEAR(static_cast<double>(made->practical_tail_frames()), c.practical, 1e-4 * c.practical);
            EXPECT_NEAR(static_cast<double>(made->tail_frames()), c.exact, 1e-4 * c.exact);
        }
    }

    // A resonance of two real poles far under the rate, which no uniform scan meets: a cut, a band-pass and a cut
    // whose joint a peak read short let past 4 full scales.
    // @relation(CAT-BIQUAD-ROWS-001, scope=function)
    TEST(biquad_rows, AJointUnderAWidePeakStaysInItsWord) {
        biquad_rows<3> rows{};
        rows.rows = {
            biquad_design<double>::from_spec({biquad_response::peaking, 0.00160983, 0.7271, -23.77})->table()[0],
            biquad_design<double>::from_spec({biquad_response::bandpass_peak, 0.00017156, 0.4637})->table()[0],
            biquad_design<double>::from_spec({biquad_response::peaking, 0.00136499, 0.9651, -13.86})->table()[0]};
        const auto held  = biquad<q31, 1, 3>::from_rows(rows);
        const auto exact = biquad<double, 1, 3>::from_rows(rows);
        ASSERT_TRUE(held.has_value() && exact.has_value());
        rows_support::runner<biquad<q31, 1, 3>>    a(*held);
        rows_support::runner<biquad<double, 1, 3>> b(*exact);
        std::vector<std::int32_t>                  in(2000);
        std::vector<std::int32_t>                  out(2000);
        std::vector<double>                        wide_in(2000);
        std::vector<double>                        wide(2000);
        double                                     worst = 0.0;
        double                                     most  = 0.0;
        for (int buffer = 0; buffer < 30; ++buffer) {
            for (std::size_t i = 0; i < in.size(); ++i) {
                const double x =
                    0.5
                    * std::sin(2.0 * k_pi * 0.00015 * (static_cast<double>(buffer) * 2000.0 + static_cast<double>(i)));
                wide_in[i] = x;
                in[i]      = static_cast<std::int32_t>(x * 2147483648.0);
            }
            a.run(in, out);
            b.run(wide_in, wide);
            for (std::size_t i = 0; i < out.size(); ++i) {
                worst = std::fmax(worst, std::fabs(static_cast<double>(out[i]) / 2147483648.0 - wide[i]));
                most  = std::fmax(most, std::fabs(wide[i]));
            }
        }
        std::printf(
            "a q31 cascade of a cut, a band-pass and a cut: within %.3g of the double stage's, whose peak is %.4f\n",
            worst, most);
        EXPECT_GT(most, 0.4);
        EXPECT_LT(worst, 1e-3);
    }

    // And a cascade whose whole gain is past 4, 9.01, where a uniform scan reads less.
    // @relation(CAT-BIQUAD-ROWS-005, scope=function)
    TEST(biquad_rows, ACascadesPeakOfTwoRealPolesIsFound) {
        biquad_rows<2> rows{};
        rows.rows = {
            biquad_design<double>::from_spec({biquad_response::peaking, 0.000100994, 0.115343, 19.0942})->table()[0],
            biquad_design<double>::from_spec({biquad_response::peaking, 0.0693184, 5.19186, 5.65051})->table()[0]};
        const auto wide = biquad_design<double, 2>::from_rows(rows);
        ASSERT_TRUE(wide.has_value());
        const auto h = catenae::response_at(*wide, 0.000100994);
        EXPECT_GT(std::hypot(h.re, h.im), 9.0);
        const auto held = biquad_design<q31, 2>::from_rows(rows);
        ASSERT_FALSE(held.has_value());
        EXPECT_EQ(held.error(), status::out_of_range);
    }

    // The tail is never under the slowest pole's own decay, and a design that is made holds a chain's sum.
    // @relation(CAT-BIQUAD-ROWS-006, scope=function)
    TEST(biquad_rows, TheExactTailIsNoShorterThanTheSlowestPolesDecay) {
        constexpr double nepers = 1416.7901; // (1024 + 1021 + 1) ln 2 is 1418.17; less a part in 1,000
        int              made   = 0;
        // The last is 1.29e9 frames, between 2^30 and 2^31, a count every target makes.
        for (const double gap : {1e-2, 1e-4, 3e-6, 1.1e-6}) {
            for (const double angle : {0.0007, 0.01, 0.4, 1.3, 3.0}) {
                const double radius = 1.0 - gap;
                const words  r{1.0, 0.0, 0.0, -2.0 * radius * std::cos(angle), radius * radius};
                const auto   design = biquad_design<double>::from_rows({{{r}}});
                if (!design) {
                    continue; // the corner is under the lowest frequency
                }
                ++made;
                EXPECT_GE(static_cast<double>(design->tail_frames()), nepers / -std::log1p(-gap))
                    << gap << " " << angle;
                EXPECT_LT(design->tail_frames(), std::size_t{1} << 31U);
            }
        }
        EXPECT_GT(made, 15);
    }

    // And a design from a spec, whose poles are a pair: their radius is the root of a2.
    // @relation(CAT-BIQUAD-DESIGN-004, scope=function)
    TEST(biquad_rows, ADoubleDesignersTailIsNoShorterEither) {
        rows_support::words w(11);
        for (int i = 0; i < rows_support::draws(3000); ++i) {
            const auto design = biquad_design<double>::from_spec(
                {biquad_response::lowpass, 1e-5 * std::pow(10.0, w.unit()), 0.6 * std::pow(200.0, w.unit())});
            ASSERT_TRUE(design.has_value());
            if (design->tail_frames() == std::numeric_limits<std::size_t>::max()) {
                EXPECT_LE(std::numeric_limits<std::size_t>::digits, 32); // past 2^31 frames there
                continue;
            }
            const double decay = -0.5 * std::log1p(design->table()[0][4] - 1.0);
            EXPECT_GE(static_cast<double>(design->tail_frames()) * decay, 1418.17); // (1024 + 1021 + 1) ln 2
        }
    }

    // @relation(CAT-BIQUAD-ROWS-006, scope=function)
    TEST(biquad_rows, ATailPastTheLimitIsRefused) {
        // One step under 1: a pole 2^-54 from the circle.
        const words nearly{1.0, 0.0, 0.0, 0.0, std::nextafter(1.0, 0.0)};
        EXPECT_TRUE(is_status<double>({{{nearly}}}, status::out_of_range));
        // Either side of 2^31 frames: 1418 nepers at a gap of 6.5e-7 and of 6.7e-7.
        const auto at = [](double gap) { return words{1.0, 0.0, 0.0, 0.0, 1.0 - 2.0 * gap}; };
        EXPECT_TRUE(is_status<double>({{{at(6.5e-7)}}}, status::out_of_range));
        const auto made = biquad<double, 1, 1>::from_rows({{{at(6.7e-7)}}});
        ASSERT_TRUE(made.has_value());
        EXPECT_GT(made->tail_frames(), std::size_t{2100000000});
        // A chain of it asks for its tail and stands.
        const auto chain = *made | catenae::gain<double, 1>(catenae::gain_design<double>{1.0, 0});
        EXPECT_EQ(chain.tail_frames(), made->tail_frames());
    }

    // @relation(CAT-BIQUAD-ROWS-007, scope=function)
    TYPED_TEST(biquad_rows_of, RowsThatPassTheirInputAreInNoNumber) {
        using sample    = TypeParam;
        const auto loud = biquad_design<double>::from_spec({biquad_response::peaking, 0.07, 2.0, 9.0});
        ASSERT_TRUE(loud.has_value());
        const auto shelf = biquad_design<double>::from_spec({biquad_response::high_shelf, 0.02, 0.7, 11.0});
        ASSERT_TRUE(shelf.has_value()); // b0 is about 3.3, so a fixed-point design has a gain shift
        for (const words& r : {k_lowpass, loud->table()[0], shelf->table()[0]}) {
            const biquad_rows<1> one{{{r}}, 0.0, latency_band::passband};
            biquad_rows<4>       padded{};
            padded.rows[0]   = r;
            padded.band      = latency_band::passband;
            const auto alone = biquad<sample, 1, 1>::from_rows(one);
            const auto wide  = biquad<sample, 1, 4>::from_rows(padded);
            ASSERT_TRUE(alone.has_value() && wide.has_value());
            if (r == shelf->table()[0]) {
                EXPECT_EQ(alone->design().gain_shift() > 0, catenae::format_traits<sample>::is_fixed_point);
            }
            EXPECT_EQ(wide->design().table()[0], alone->design().table()[0]);
            EXPECT_EQ(wide->design().gain_shift(), alone->design().gain_shift());
            EXPECT_EQ(wide->latency().nominal, alone->latency().nominal);
            EXPECT_EQ(wide->latency().deviation, alone->latency().deviation);
            EXPECT_EQ(wide->tail_frames(), alone->tail_frames());
            EXPECT_EQ(wide->practical_tail_frames(), alone->practical_tail_frames());
            EXPECT_EQ(wide->flush_residue(), alone->flush_residue());

            // And the output is the same, bit for bit.
            using value = catenae::storage_t<sample>;
            std::array<value, 64> in{};
            std::array<value, 64> a{};
            std::array<value, 64> b{};
            in[0] = static_cast<value>(catenae::format_traits<sample>::is_fixed_point
                                           ? static_cast<value>(std::numeric_limits<value>::max() / 4)
                                           : static_cast<value>(1));
            rows_support::runner<biquad<sample, 1, 1>> ra(*alone);
            rows_support::runner<biquad<sample, 1, 4>> rb(*wide);
            ra.run(in, a);
            rb.run(in, b);
            EXPECT_EQ(a, b);
        }
    }

    // Where the slowest pole's own decay is the longer, it is the padded design's too, and no section's frame is
    // taken from it.
    // @relation(CAT-BIQUAD-ROWS-006, CAT-BIQUAD-ROWS-007, scope=function)
    TEST(biquad_rows, APolesOwnDecayIsInNoSectionsCount) {
        const auto sharp = biquad_design<double>::from_spec({biquad_response::lowpass, 1e-5, 45.0});
        ASSERT_TRUE(sharp.has_value());
        biquad_rows<8> padded{};
        padded.rows[0]   = sharp->table()[0];
        const auto alone = biquad_design<double>::from_rows({sharp->table()});
        const auto wide  = biquad_design<double, 8>::from_rows(padded);
        ASSERT_TRUE(alone.has_value() && wide.has_value());
        EXPECT_EQ(wide->tail_frames(), alone->tail_frames());
        EXPECT_EQ(alone->tail_frames(), sharp->tail_frames());
    }

    // @relation(CAT-BIQUAD-ROWS-006, CAT-BIQUAD-ROWS-009, scope=function)
    TEST(biquad_rows, ARampThatTakesATailPastTheLimitIsRefused) {
        using ramped_design = catenae::ramped_biquad_design<double, 1>;
        using ramped        = catenae::ramped_biquad<double, 1, 1>;
        const biquad_rows<1> rows{{{{1.0, 0.0, 0.0, 0.0, 1.0 - 2e-6}}}}; // about 1.4e9 frames
        const stage_latency  told{0.0f, 0.0f};
        const auto           filter = biquad_design<double>::from_rows(rows);
        ASSERT_TRUE(filter.has_value());
        const auto most = static_cast<std::uint32_t>((std::size_t{1} << 31U) - 1 - filter->tail_frames());
        for (const std::uint32_t frames : {most + 1, std::uint32_t{0x80000000U}, std::uint32_t{0xFFFFFFFFU}}) {
            EXPECT_EQ(ramped_design::from_rows(rows, frames).error(), status::out_of_range);
            EXPECT_EQ(ramped_design::from_rows(rows, told, frames).error(), status::out_of_range);
            EXPECT_EQ(ramped::from_rows(rows, frames).error(), status::out_of_range);
            EXPECT_EQ(ramped::from_rows(rows, told, frames).error(), status::out_of_range);
        }
        const auto made = ramped::from_rows(rows, most);
        ASSERT_TRUE(made.has_value());
        EXPECT_EQ(made->tail_frames(), (std::size_t{1} << 31U) - 1);
        EXPECT_EQ((catenae::chain(*made)).tail_frames(), made->tail_frames());
    }

    // @relation(CAT-BIQUAD-ROWS-009, scope=function)
    TYPED_TEST(biquad_rows_of, TheStagesAreMadeFromRows) {
        using sample = TypeParam;
        const biquad_rows<1> rows{{{k_lowpass}}, 0.0, latency_band::passband};
        const biquad_rows<1> wrong{{{k_lowpass}}, k_nan};
        const auto           design = biquad_design<sample>::from_rows(rows);
        ASSERT_TRUE(design.has_value());
        const auto plain  = biquad<sample, 2, 1>::from_rows(rows);
        const auto stated = biquad<sample, 2, 1>::from_rows(rows, stage_latency{4.0f, 1.0f});
        const auto ramped = catenae::ramped_biquad_design<sample, 1>::from_rows(rows, 480);
        const auto ramped_told =
            catenae::ramped_biquad_design<sample, 1>::from_rows(rows, stage_latency{4.0f, 1.0f}, 480);
        const auto moving      = catenae::ramped_biquad<sample, 2, 1>::from_rows(rows, 480);
        const auto moving_told = catenae::ramped_biquad<sample, 2, 1>::from_rows(rows, stage_latency{4.0f, 1.0f}, 480);
        ASSERT_TRUE(plain && stated && ramped && ramped_told && moving && moving_told);
        EXPECT_EQ(plain->design().table(), design->table());
        EXPECT_EQ(ramped->filter.table(), design->table());
        EXPECT_EQ(moving->design().filter.table(), design->table());
        expect_same_numbers(plain->design(), *design);
        expect_same_numbers(ramped->filter, *design);
        expect_same_numbers(moving->design().filter, *design);
        EXPECT_EQ(ramped->ramp_frames, 480U);
        EXPECT_EQ(moving->design().ramp_frames, 480U);
        for (const stage_latency l : {stated->latency(), ramped_told->filter.latency(), moving_told->latency()}) {
            EXPECT_EQ(l.nominal, 4.0f);
            EXPECT_EQ(l.deviation, 1.0f);
        }
        EXPECT_EQ((biquad<sample, 2, 1>::from_rows(wrong).error()), status::invalid_argument);
        EXPECT_EQ((catenae::ramped_biquad_design<sample, 1>::from_rows(wrong, 480).error()), status::invalid_argument);
        EXPECT_EQ((catenae::ramped_biquad<sample, 2, 1>::from_rows(wrong, 480).error()), status::invalid_argument);
    }

    /// Rows of two sections for the i-th try: of any bits, or of any poles and a numerator of any size.
    biquad_rows<2> any_rows(rows_support::words& w, int i) {
        biquad_rows<2> rows{};
        for (words& r : rows.rows) {
            if (i % 3 == 0) {
                for (double& x : r) {
                    x = w.any();
                }
            }
            else {
                // Poles of any radius and kind, and a numerator over many decades.
                const double p    = w.between(-1.05, 1.05);
                const double q    = w.between(-1.05, 1.05);
                const double a    = w.between(0.0, k_pi);
                const double size = std::exp(w.between(-60.0, 60.0) * (i % 3 == 1 ? 1.0 : 0.02));
                r = {size * w.between(-1.0, 1.0), size * w.between(-2.0, 2.0), size * w.between(-1.0, 1.0),
                     i % 2 == 0 ? p + q : -2.0 * p * std::cos(a), i % 2 == 0 ? p * q : p * p};
            }
        }
        rows.reference_frequency = i % 5 == 0 ? w.any() : w.between(0.0, 0.5);
        rows.band                = static_cast<latency_band>(w.next() % (i % 7 == 0 ? 4U : 2U));
        return rows;
    }

    // Rows of any bits, and rows near a stage's: the program stands, a design that is made states finite
    // numbers and a tail a chain holds, and one that is not says which of the two it is.
    // @relation(CAT-BIQUAD-ROWS-004, CAT-BIQUAD-ROWS-005, CAT-BIQUAD-ROWS-006, scope=function)
    TYPED_TEST(biquad_rows_of, AnyBitsMakeADesignOrAStatus) {
        using sample                = TypeParam;
        constexpr int       k_tries = rows_support::draws(1500);
        rows_support::words w(0x9E3779B97F4A7C15U);
        int                 made    = 0;
        int                 invalid = 0;
        int                 outside = 0;
        for (int i = 0; i < k_tries; ++i) {
            const biquad_rows<2> rows   = any_rows(w, i);
            const auto           design = biquad_design<sample, 2>::from_rows(rows);
            if (!design) {
                invalid += design.error() == status::invalid_argument ? 1 : 0;
                outside += design.error() == status::out_of_range ? 1 : 0;
                continue;
            }
            ++made;
            EXPECT_TRUE(std::isfinite(design->latency().nominal));
            EXPECT_TRUE(std::isfinite(design->latency().deviation));
            EXPECT_GE(design->latency().deviation, 0.0f);
            EXPECT_LT(design->tail_frames(), std::size_t{1} << 31U);
            EXPECT_LT(design->practical_tail_frames(), std::size_t{1} << 31U);
            EXPECT_LT(design->flush_residue(), 1.0f);
            const auto chain = biquad<sample, 1, 2>(*design)
                               | biquad<sample, 1, 1>(*biquad_design<sample>::from_rows(biquad_rows<1>{}));
            EXPECT_GE(chain.tail_frames(), design->tail_frames());
        }
        EXPECT_EQ(made + invalid + outside, k_tries);
        EXPECT_GT(made, k_tries / 25);
        EXPECT_GT(invalid, k_tries / 25);
        EXPECT_GT(outside, k_tries / 25);
    }

    /// A design's magnitude at f, in dB.
    template <typename Design>
    double level_at(const Design& design, double f) {
        const auto h = catenae::response_at(design, f);
        return 20.0 * std::log10(std::hypot(h.re, h.im));
    }

    // A limit: a float bell at the lowest corner holds the words of another, and the reader says so.
    // @relation(CAT-BIQUAD-ROWS-010, scope=function)
    TEST(biquad_rows, TheWordsOfALowCornerCanBeAnotherFilter) {
        const auto spec = biquad_spec{biquad_response::peaking, 1e-4, 2.0, 6.0};
        const auto wide = biquad_design<double>::from_spec(spec);
        const auto held = biquad_design<float>::from_rows({{{wide->table()[0]}}});
        ASSERT_TRUE(held.has_value());
        double worst = 0.0;
        for (const double x : rows_support::octave_tangents(96)) {
            const double f = std::atan(x) / k_pi;
            worst          = std::fmax(worst, std::fabs(level_at(*held, f) - level_at(*wide, f)));
        }
        worst = std::fmax(worst, std::fabs(level_at(*held, 1e-4) - level_at(*wide, 1e-4)));
        std::printf("a float bell of +6 dB at 1e-4, Q 2: %.3f dB from its rows\n", worst);
        EXPECT_NEAR(worst, 1.593, 0.02);
        // At a hundredth it is its rows'.
        const auto high      = biquad_design<double>::from_spec({biquad_response::peaking, 1e-2, 2.0, 6.0});
        const auto high_held = biquad_design<float>::from_rows({{{high->table()[0]}}});
        EXPECT_NEAR(level_at(*high_held, 1e-2), level_at(*high, 1e-2), 1e-3);
    }

    // A limit: at Nyquist a q31 low-pass passes nothing, its words' two zeros stand apart, and what is read there
    // is theirs; its deviation from DC over what it passes is a filter's.
    // @relation(CAT-BIQUAD-ROWS-011, CAT-ROWS-SCAN-001, scope=function)
    TEST(biquad_rows, ANominalWhereNothingPassesIsTheWords) {
        double largest = 0.0;
        for (int i = 0; i < 40; ++i) {
            const auto exact =
                biquad_design<double>::from_spec({biquad_response::lowpass, 0.05 + 1e-4 * i, 0.7071067811865476});
            const auto at_end = biquad_design<q31>::from_rows({exact->table(), 0.5, latency_band::passband});
            const auto every  = biquad_design<q31>::from_rows({exact->table(), 0.0, latency_band::everywhere});
            const auto truth  = biquad_design<double>::from_rows({exact->table(), 0.0, latency_band::everywhere});
            ASSERT_TRUE(at_end.has_value() && every.has_value() && truth.has_value());
            largest = std::fmax(largest, std::fabs(static_cast<double>(at_end->latency().nominal)));
            EXPECT_NEAR(static_cast<double>(every->latency().deviation),
                        static_cast<double>(truth->latency().deviation),
                        0.05 * static_cast<double>(truth->latency().deviation));
        }
        std::printf("a q31 low-pass read at Nyquist: a nominal of up to %.4g frames\n", largest);
        EXPECT_GT(largest, 1e7);
    }

    // A limit: the two kinds of design whose rows are refused.
    // @relation(CAT-BIQUAD-ROWS-012, scope=function)
    TEST(biquad_rows, AShelfPastTheLowestAndATailPastTheLimitDoNotComeBack) {
        const auto shelf = biquad_design<double>::from_spec({biquad_response::low_shelf, 1e-5, 0.7, 18.0});
        ASSERT_TRUE(shelf.has_value());
        EXPECT_TRUE(is_status<double>({shelf->table()}, status::out_of_range));
        const auto sharp = biquad_design<double>::from_spec({biquad_response::lowpass, 1e-5, 60.0});
        ASSERT_TRUE(sharp.has_value());
        EXPECT_GE(sharp->tail_frames(), std::size_t{1} << 31U);
        EXPECT_TRUE(is_status<double>({sharp->table()}, status::out_of_range));
        const auto blunt = biquad_design<double>::from_spec({biquad_response::lowpass, 1e-5, 40.0});
        ASSERT_TRUE(blunt.has_value());
        EXPECT_TRUE(biquad_design<double>::from_rows({blunt->table()}).has_value());
    }

} // namespace
