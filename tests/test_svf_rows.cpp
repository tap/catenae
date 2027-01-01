/// @file test_svf_rows.cpp
/// @brief A caller's own sections of the state-variable filter (include/catenae/svf_rows.h): what is
/// made of them, what is refused, the round trip with the designer, and the stage.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/latency_band.h"
#include "catenae/response.h"
#include "catenae/svf.h"
#include "catenae/svf_rows.h"
#include "catenae_test/floating_point.h"
#include "rows_support.h"
#include "stated_bound_support.h"

namespace {

    using catenae::latency_band;
    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using catenae::stage_latency;
    using catenae::status;
    using catenae::svf;
    using catenae::svf_design;
    using catenae::svf_response;
    using catenae::svf_rows;
    using catenae::svf_spec;
    using rows_support::expect_same_numbers;

    template <typename S>
    using real_of = typename svf_rows<S, 1>::real;

    template <typename S>
    constexpr bool k_fixed = catenae::format_traits<S>::is_fixed_point;

    /// The rows of a spec's design in the designer's own type, with what its response is read by.
    template <typename S, std::size_t K>
    svf_rows<S, K> rows_as_designed(const svf_spec<S>& spec) {
        using real          = real_of<S>;
        using words         = std::conditional_t<std::is_same<S, double>::value, double, float>;
        const auto     made = svf_design<words, K>::from_spec(svf_spec<words>{}
                                                                  .with_response(spec.response)
                                                                  .with_frequency(spec.frequency)
                                                                  .with_q(spec.q)
                                                                  .with_gain_db(spec.gain_db)
                                                                  .with_position(spec.position)
                                                                  .with_resonance(spec.resonance));
        svf_rows<S, K> rows{};
        EXPECT_TRUE(made.has_value());
        if (made) {
            rows.rows = made->rows();
        }
        const svf_response r     = spec.response;
        const bool         every = r == svf_response::allpass || r == svf_response::bell || r == svf_response::low_shelf
                           || r == svf_response::high_shelf;
        const bool corner =
            r == svf_response::bandpass || (r == svf_response::morph && !(spec.position > static_cast<real>(0.5)));
        rows.band = every ? latency_band::everywhere : latency_band::passband;
        rows.reference_frequency =
            r == svf_response::highpass ? static_cast<real>(0.5) : (corner ? spec.frequency : real{0});
        rows.ramp_frames = spec.ramp_frames;
        return rows;
    }

    template <typename S>
    svf_rows<S, 1> lowpass_rows() {
        return rows_as_designed<S, 1>(svf_spec<S>{}.with_frequency(static_cast<real_of<S>>(0.05)));
    }

    template <typename S>
    bool is_status(const svf_rows<S, 1>& rows, status expected) {
        const auto made = svf_design<S, 1>::from_rows(rows);
        return !made && made.error() == expected;
    }

    template <typename S>
    class svf_rows_of : public ::testing::Test {};

    using formats = ::testing::Types<float, double, q15, q31, q4_27>;
    TYPED_TEST_SUITE(svf_rows_of, formats, );

    // @relation(CAT-SVF-ROWS-001, scope=function)
    TYPED_TEST(svf_rows_of, TheDefaultPassesItsInput) {
        using sample      = TypeParam;
        const auto design = svf_design<sample, 2>::from_rows(svf_rows<sample, 2>{});
        ASSERT_TRUE(design.has_value());
        const double one = k_fixed<sample> ? 67108864.0 : 1.0;
        for (const auto& r : design->rows()) {
            EXPECT_EQ(static_cast<double>(r[0]), one);
            EXPECT_EQ(static_cast<double>(r[1]), 2.0 * one);
            EXPECT_EQ(static_cast<double>(r[2]), one);
            EXPECT_EQ(static_cast<double>(r[3]), 0.0);
            EXPECT_EQ(static_cast<double>(r[4]), 0.0);
        }
        EXPECT_EQ(design->latency().nominal, 0.0f);
        EXPECT_EQ(design->latency().deviation, 0.0f);
        EXPECT_EQ(design->ramp_frames(), 0U);
    }

    template <typename S, std::size_t K>
    void trip(int& made) {
        using real = real_of<S>;
        for (int response = 0; response < 10; ++response) {
            for (const double f : {3e-4, 0.0104, 0.05, 0.21, 0.4}) {
                for (const double q : {0.3, 0.70710678, 12.0}) {
                    for (const double g : {-14.0, 0.00001, 9.0}) {
                        const svf_spec<S> spec = svf_spec<S>{}
                                                     .with_response(static_cast<svf_response>(response))
                                                     .with_frequency(static_cast<real>(f))
                                                     .with_q(static_cast<real>(q))
                                                     .with_gain_db(static_cast<real>(g))
                                                     .with_position(static_cast<real>((g + 14.0) / 25.0))
                                                     .with_resonance(static_cast<real>(0.4))
                                                     .with_ramp_frames(96);
                        const auto wanted = svf_design<S, K>::from_spec(spec);
                        if (!wanted) {
                            continue;
                        }
                        ++made;
                        const auto back = svf_design<S, K>::from_rows(rows_as_designed<S, K>(spec));
                        ASSERT_TRUE(back.has_value()) << response << " " << f << " " << q << " " << g;
                        EXPECT_EQ(back->rows(), wanted->rows()) << response << " " << f << " " << q << " " << g;
                        EXPECT_EQ(back->derived(), wanted->derived());
                        EXPECT_EQ(back->ramp_frames(), 96U);
                        expect_same_numbers(*back, *wanted);
                    }
                }
            }
        }
    }

    // @relation(CAT-SVF-ROWS-001, CAT-SVF-ROWS-008, scope=function)
    TYPED_TEST(svf_rows_of, ADesignersRowsGiveItsDesignBack) {
        using sample = TypeParam;
        int made     = 0;
        trip<sample, 1>(made);
        EXPECT_GT(made, 200);
        if constexpr (!k_fixed<sample>) {
            trip<sample, 2>(made);
            trip<sample, 3>(made);
            trip<sample, 4>(made);
            EXPECT_GT(made, 900);
        }
    }

    // Two to four sections in fixed point, whose counts are long: a few of each.
    // @relation(CAT-SVF-ROWS-008, scope=function)
    TYPED_TEST(svf_rows_of, ACascadesRowsComeBack) {
        using sample = TypeParam;
        using real   = real_of<sample>;
        struct shape {
            svf_response response;
            double       frequency;
            double       resonance;
        };
        // The last two are cascades whose numerators, g in them, are far under their mixes: four sections of 1e-3 or
        // less multiply their powers past what a float holds.
        for (const shape& at : {shape{svf_response::lowpass, 0.03, 0.0}, shape{svf_response::bandpass, 0.03, 0.0},
                                shape{svf_response::morph, 0.03, 0.0}, shape{svf_response::lowpass, 4e-4, 0.05},
                                shape{svf_response::morph, 1.5e-3, 0.02}}) {
            const auto spec = svf_spec<sample>{}
                                  .with_response(at.response)
                                  .with_frequency(static_cast<real>(at.frequency))
                                  .with_resonance(static_cast<real>(at.resonance))
                                  .with_position(static_cast<real>(0.6));
            const auto two   = svf_design<sample, 2>::from_spec(spec);
            const auto three = svf_design<sample, 3>::from_spec(spec);
            const auto four  = svf_design<sample, 4>::from_spec(spec);
            ASSERT_TRUE(two.has_value() && three.has_value() && four.has_value());
            const auto two_back   = svf_design<sample, 2>::from_rows(rows_as_designed<sample, 2>(spec));
            const auto three_back = svf_design<sample, 3>::from_rows(rows_as_designed<sample, 3>(spec));
            const auto four_back  = svf_design<sample, 4>::from_rows(rows_as_designed<sample, 4>(spec));
            ASSERT_TRUE(two_back.has_value() && three_back.has_value() && four_back.has_value());
            EXPECT_EQ(two_back->rows(), two->rows());
            EXPECT_EQ(three_back->rows(), three->rows());
            EXPECT_EQ(four_back->rows(), four->rows());
            expect_same_numbers(*two_back, *two);
            expect_same_numbers(*three_back, *three);
            expect_same_numbers(*four_back, *four);
        }
    }

    // @relation(CAT-SVF-ROWS-002, scope=function)
    TYPED_TEST(svf_rows_of, TheNominalIsTheReadingAtTheReference) {
        using sample = TypeParam;
        using real   = real_of<sample>;
        for (const real reference : {real{0}, static_cast<real>(0.05), static_cast<real>(0.31)}) {
            const auto design =
                svf_design<sample, 1>::from_rows(lowpass_rows<sample>().with_reference_frequency(reference));
            ASSERT_TRUE(design.has_value());
            EXPECT_EQ(design->latency().nominal, static_cast<float>(catenae::group_delay_at(*design, reference)));
        }
    }

    // The level of the mixes is in neither number of the latency, and the tail and the residue grow by it.
    // @relation(CAT-SVF-ROWS-002, CAT-SVF-ROWS-006, scope=function)
    TEST(svf_rows, TheMixesLevelIsNotInTheLatency) {
        const auto rows = rows_as_designed<float, 2>(
            svf_spec<float>{}.with_response(svf_response::bandpass).with_frequency(0.03f).with_resonance(0.5f));
        const auto plain = svf_design<float, 2>::from_rows(rows);
        ASSERT_TRUE(plain.has_value());
        for (const int up : {20, 50, 100, -60}) {
            svf_rows<float, 2> level = rows;
            for (auto& r : level.rows) {
                for (std::size_t j = 2; j < 5; ++j) {
                    r[j] = std::ldexp(r[j], up);
                }
            }
            const auto made = svf_design<float, 2>::from_rows(level);
            if (up == 100) {
                EXPECT_FALSE(made.has_value()); // 2^200 smallest normals are past full scale
                continue;
            }
            ASSERT_TRUE(made.has_value()) << up;
            EXPECT_EQ(made->latency().nominal, plain->latency().nominal) << up;
            EXPECT_EQ(made->latency().deviation, plain->latency().deviation) << up;
            if (up > 0) {
                EXPECT_GT(made->tail_frames(), plain->tail_frames());
                EXPECT_GT(made->flush_residue(), plain->flush_residue());
            }
        }
    }

    // The level is taken out before the bound is worked out, or two mixes of 1e30 and 1e-30 would be past what a
    // float holds; and the wait for it is the slowest pole's, for the sections before the last.
    // @relation(CAT-SVF-ROWS-006, scope=function)
    TEST(svf_rows, ALevelIsTakenOutOfTheTailAndWaitedFor) {
        const auto of = [](float first, float second) {
            svf_rows<float, 2> rows{};
            rows.rows[0] = {0.1f, 1.0f, 0.0f, 0.0f, first};
            rows.rows[1] = {0.1f, 1.0f, 0.0f, 0.0f, second};
            return svf_design<float, 2>::from_rows(rows);
        };
        const auto plain  = of(4.0f, 1.0f);
        const auto apart  = of(1e30f, 1e-30f);
        const auto louder = of(std::ldexp(1.0f, 60), 1.0f);
        const auto loud   = of(std::ldexp(1.0f, 20), 1.0f);
        const auto after  = of(4.0f, std::ldexp(1.0f, 20));
        ASSERT_TRUE(plain && apart && louder && loud && after);
        // |p|^2 is (1 - g k + g^2) / (1 + g k + g^2).
        const double decay = 0.5 * std::log(1.11 / 0.91);
        EXPECT_GE(static_cast<double>(apart->tail_frames() - plain->tail_frames()), 27.0 * std::log(10.0) / decay);
        const double waited = static_cast<double>(louder->tail_frames() - loud->tail_frames());
        EXPECT_NEAR(waited, 40.0 * std::log(2.0) / decay, 0.01 * waited);
        EXPECT_NEAR(static_cast<double>(louder->practical_tail_frames() - loud->practical_tail_frames()), waited,
                    0.02 * waited);
        // The last section's level is in the residue alone.
        EXPECT_NEAR(static_cast<double>(after->tail_frames()), static_cast<double>(plain->tail_frames()), 30.0);
        EXPECT_GT(after->flush_residue(), 1e5f * plain->flush_residue());
    }

    // The tail of rows whose mixes are far from 1 is the stage's: the states after it are under the level they are
    // held at, run in the kernel from the largest input.
    // @relation(CAT-SVF-ROWS-006, scope=function)
    TEST(svf_rows, TheTailOfALoudRowIsLongEnough) {
        const catenae_test::flush_to_zero_scope flushed(true);
        svf_rows<float, 2>                      rows{};
        rows.rows[0]     = {0.2f, 0.5f, 0.0f, 0.0f, 1e15f};
        rows.rows[1]     = {0.02f, 0.3f, 0.0f, 0.0f, 1.0f};
        const auto stage = svf<float, 1, 2>::from_rows(rows);
        ASSERT_TRUE(stage.has_value());
        rows_support::runner<svf<float, 1, 2>> held(*stage);
        std::vector<float>                     in(4096, 0.0f);
        std::vector<float>                     out(4096, 0.0f);
        for (std::size_t i = 0; i < 64; ++i) {
            in[i] = 1.0f;
        }
        held.run(in, out);
        std::size_t zeros = in.size() - 64;
        std::fill(in.begin(), in.end(), 0.0f);
        float last = 0.0f;
        while (zeros < stage->tail_frames() + in.size()) {
            held.run(in, out);
            last = 0.0f;
            for (std::size_t i = 0; i < in.size(); ++i) {
                if (zeros + i >= stage->tail_frames()) {
                    last = std::fmax(last, std::fabs(out[i]));
                }
            }
            zeros += in.size();
        }
        EXPECT_LE(last, stage->flush_residue());
    }

    // @relation(CAT-SVF-ROWS-003, scope=function)
    TYPED_TEST(svf_rows_of, AStatedLatencyIsTheCallers) {
        using sample    = TypeParam;
        using real      = real_of<sample>;
        const auto read = svf_design<sample, 1>::from_rows(lowpass_rows<sample>());
        ASSERT_TRUE(read.has_value());
        const auto rows = lowpass_rows<sample>()
                              .with_reference_frequency(std::numeric_limits<real>::quiet_NaN())
                              .with_band(static_cast<latency_band>(9));
        const auto stated = svf_design<sample, 1>::from_rows(rows, stage_latency{-3.25f, 1.5f});
        ASSERT_TRUE(stated.has_value());
        EXPECT_EQ(stated->latency().nominal, -3.25f);
        EXPECT_EQ(stated->latency().deviation, 1.5f);
        EXPECT_EQ(stated->rows(), read->rows());
        EXPECT_EQ(stated->tail_frames(), read->tail_frames());
        EXPECT_EQ(stated->flush_residue(), read->flush_residue());
        const auto zero = svf_design<sample, 1>::from_rows(rows, stage_latency{2.0f, -0.0f});
        ASSERT_TRUE(zero.has_value());
        EXPECT_EQ(rows_support::bits_of(zero->latency().deviation), 0U);
    }

    // @relation(CAT-SVF-ROWS-003, CAT-SVF-ROWS-005, scope=function)
    TEST(svf_rows, AStatedDeviationBelowZeroIsRefusedByItsBits) {
        namespace sb = stated_bound_support;
        for (const bool flushed : {false, true}) {
            const catenae_test::flush_to_zero_scope scope(flushed);
            for (const std::uint32_t below :
                 {sb::k_below | sb::k_least, sb::k_below | sb::k_normal, std::uint32_t{0xBF800000U}}) {
                const auto made =
                    svf_design<float, 1>::from_rows(lowpass_rows<float>(), stage_latency{1.0f, sb::of_bits(below)});
                EXPECT_FALSE(made.has_value());
                EXPECT_EQ(made.error(), status::out_of_range);
            }
        }
    }

    // @relation(CAT-SVF-ROWS-004, scope=function)
    TYPED_TEST(svf_rows_of, ANumberNotFiniteIsInvalidWhateverElseIsWrong) {
        using sample            = TypeParam;
        using real              = real_of<sample>;
        constexpr real infinity = std::numeric_limits<real>::infinity();
        for (const real x : {std::numeric_limits<real>::quiet_NaN(), infinity, -infinity}) {
            for (std::size_t j = 0; j < 5; ++j) {
                svf_rows<sample, 1> rows = lowpass_rows<sample>();
                rows.rows[0][j]          = x;
                EXPECT_TRUE(is_status<sample>(rows, status::invalid_argument)) << j;
                EXPECT_TRUE(is_status<sample>(rows.with_reference_frequency(real{2}), status::invalid_argument)) << j;
            }
            EXPECT_TRUE(
                is_status<sample>(lowpass_rows<sample>().with_reference_frequency(x), status::invalid_argument));
            EXPECT_TRUE(is_status<sample>(svf_rows<sample, 1>{}
                                              .with_rows({{{real{-1}, real{2}, real{1}, real{0}, real{0}}}})
                                              .with_reference_frequency(x),
                                          status::invalid_argument));
            const auto wide = static_cast<float>(x);
            EXPECT_EQ((svf_design<sample, 1>::from_rows(lowpass_rows<sample>(), {wide, 0.0f}).error()),
                      status::invalid_argument);
            EXPECT_EQ((svf_design<sample, 1>::from_rows(lowpass_rows<sample>(), {0.0f, wide}).error()),
                      status::invalid_argument);
        }
        EXPECT_TRUE(is_status<sample>(lowpass_rows<sample>().with_band(static_cast<latency_band>(2)),
                                      status::invalid_argument));
    }

    // @relation(CAT-SVF-ROWS-005, scope=function)
    TYPED_TEST(svf_rows_of, WhatIsNoStagesIsOutOfRange) {
        using sample    = TypeParam;
        using real      = real_of<sample>;
        const auto rows = lowpass_rows<sample>();
        EXPECT_TRUE(is_status<sample>(rows.with_reference_frequency(static_cast<real>(-0.001)), status::out_of_range));
        EXPECT_TRUE(is_status<sample>(rows.with_reference_frequency(static_cast<real>(0.5001)), status::out_of_range));
        EXPECT_TRUE(is_status<sample>(rows.with_ramp_frames(16777217), status::out_of_range));
        EXPECT_TRUE((svf_design<sample, 1>::from_rows(rows.with_ramp_frames(16777216)).has_value()));
        const auto with = [&rows](std::size_t j, double x) {
            svf_rows<sample, 1> out = rows;
            out.rows[0][j]          = static_cast<real>(x);
            return out;
        };
        for (const double g : {0.0, -1.0, 3e-5, 4e4}) {
            EXPECT_TRUE(is_status<sample>(with(0, g), status::out_of_range)) << g;
        }
        for (const double k : {0.0, -0.5, 0.0099, 16.1}) {
            EXPECT_TRUE(is_status<sample>(with(1, k), status::out_of_range)) << k;
        }
        // A mix past the word, in fixed point alone.
        for (const double m : {33.0, -40.0}) {
            EXPECT_EQ((svf_design<sample, 1>::from_rows(with(4, m)).has_value()), !k_fixed<sample>) << m;
        }
    }

    // Mixes whose words are all zeros are another filter, a silent one; what the rows give as zeros is made.
    // @relation(CAT-SVF-ROWS-005, scope=function)
    TYPED_TEST(svf_rows_of, MixesThatRoundToZerosAreRefused) {
        using sample     = TypeParam;
        using real       = real_of<sample>;
        const auto mixed = [](double low) {
            svf_rows<sample, 1> rows{};
            rows.rows[0] = {static_cast<real>(0.1), real{1}, real{0}, real{0}, static_cast<real>(low)};
            return svf_design<sample, 1>::from_rows(rows).has_value();
        };
        // Half of Q5.26's last bit is 7.45e-9: under it, and over it.
        EXPECT_EQ(mixed(7.4e-9), !k_fixed<sample>);
        EXPECT_EQ(mixed(-7.4e-9), !k_fixed<sample>);
        EXPECT_TRUE(mixed(7.6e-9));
        EXPECT_TRUE(mixed(0.0));
    }

    // A cascade whose second section's states pass their limits for a full-scale input.
    // @relation(CAT-SVF-ROWS-005, scope=function)
    TYPED_TEST(svf_rows_of, StatesPastTheirLimitAreRefusedInFixedPoint) {
        using sample = TypeParam;
        using real   = real_of<sample>;
        svf_rows<sample, 2> rows{};
        rows.rows[0]    = {static_cast<real>(0.1), static_cast<real>(0.02), real{0}, real{0}, real{20}};
        rows.rows[1]    = {static_cast<real>(0.1), static_cast<real>(0.02), real{0}, real{0}, real{1}};
        const auto made = svf_design<sample, 2>::from_rows(rows);
        EXPECT_EQ(made.has_value(), !k_fixed<sample>);
    }

    // @relation(CAT-SVF-ROWS-007, scope=function)
    TYPED_TEST(svf_rows_of, RowsThatPassTheirInputAreInNoNumber) {
        using sample     = TypeParam;
        using real       = real_of<sample>;
        const auto alone = svf<sample, 1, 1>::from_rows(lowpass_rows<sample>());
        ASSERT_TRUE(alone.has_value());
        for (const double g : {1.0, 0.001}) {
            svf_rows<sample, 4> padded{};
            padded.rows[0] = lowpass_rows<sample>().rows[0];
            padded.band    = latency_band::passband;
            for (std::size_t k = 1; k < 4; ++k) {
                padded.rows[k][0] = static_cast<real>(g);
            }
            const auto wide = svf<sample, 1, 4>::from_rows(padded);
            ASSERT_TRUE(wide.has_value());
            EXPECT_EQ(wide->latency().nominal, alone->latency().nominal);
            EXPECT_EQ(wide->latency().deviation, alone->latency().deviation);
            EXPECT_EQ(wide->tail_frames(), alone->tail_frames());
            EXPECT_EQ(wide->practical_tail_frames(), alone->practical_tail_frames());
            if constexpr (k_fixed<sample>) {
                EXPECT_GE(wide->flush_residue(), alone->flush_residue());
            }
            else {
                EXPECT_EQ(wide->flush_residue(), alone->flush_residue());
                std::array<sample, 64> in{};
                std::array<sample, 64> a{};
                std::array<sample, 64> b{};
                in[0] = sample{1};
                rows_support::runner<svf<sample, 1, 1>> ra(*alone);
                rows_support::runner<svf<sample, 1, 4>> rb(*wide);
                ra.run(in, a);
                rb.run(in, b);
                EXPECT_EQ(a, b);
            }
        }
    }

    // In fixed point such a section rounds its input, and that is in the residue: a low-pass whose own roundings
    // come to just under half a bit of q15 states 0, and with three such sections after it one bit.
    // @relation(CAT-SVF-ROWS-007, scope=function)
    TEST(svf_rows, AnIdleSectionsRoundingIsInTheResidue) {
        svf_rows<q15, 1> one{};
        one.rows[0] = {0.00305f, 1.0f, 0.0f, 0.0f, 1.0f};
        svf_rows<q15, 4> four{};
        four.rows[0]     = one.rows[0];
        const auto alone = svf_design<q15, 1>::from_rows(one);
        const auto wide  = svf_design<q15, 4>::from_rows(four);
        ASSERT_TRUE(alone.has_value() && wide.has_value());
        EXPECT_EQ(alone->flush_residue(), 0.0f);
        EXPECT_EQ(wide->flush_residue(), 1.0f / 32768.0f);
    }

    // A last row with a k of 2 and a mix of 1 that adds the band passes another signal, and is in every number.
    // @relation(CAT-SVF-ROWS-007, scope=function)
    TYPED_TEST(svf_rows_of, ARowThatAddsTheBandIsNotIdle) {
        using sample = TypeParam;
        using real   = real_of<sample>;
        svf_rows<sample, 2> rows{};
        rows.rows[0]     = lowpass_rows<sample>().rows[0];
        const auto plain = svf_design<sample, 2>::from_rows(rows);
        for (const std::size_t j : {std::size_t{3}, std::size_t{4}}) {
            svf_rows<sample, 2> moved = rows;
            moved.rows[1]             = {static_cast<real>(0.002), real{2}, real{1}, real{0}, real{0}};
            moved.rows[1][j]          = static_cast<real>(0.5);
            const auto design         = svf_design<sample, 2>::from_rows(moved);
            ASSERT_TRUE(plain.has_value() && design.has_value());
            EXPECT_GT(design->tail_frames(), plain->tail_frames());
            EXPECT_GT(design->latency().deviation, plain->latency().deviation);
        }
    }

    // @relation(CAT-SVF-ROWS-003, CAT-SVF-ROWS-005, scope=function)
    TEST(svf_rows, ALatencyPastAFloatIsRefusedAndAStatedOneIsMade) {
        const catenae_test::flush_to_zero_scope kept(false); // the float row's mix times its g is under the normals
        svf_rows<double, 1>                     wide{};
        wide.rows[0] = {0.1, 1.0, 1e-100, 1.0, 0.0}; // at DC almost nothing passes, and its delay is 1e100's
        EXPECT_TRUE(is_status<double>(wide, status::out_of_range));
        EXPECT_TRUE((svf_design<double, 1>::from_rows(wide, stage_latency{0.0f, 1.0f}).has_value()));
        svf_rows<float, 1> narrow{};
        narrow.rows[0] = {0.01f, 1.0f, 1.2e-38f, 1.0f, 0.0f};
        EXPECT_TRUE(is_status<float>(narrow, status::out_of_range));
        EXPECT_TRUE((svf_design<float, 1>::from_rows(narrow, stage_latency{0.0f, 1.0f}).has_value()));
    }

    // @relation(CAT-SVF-ROWS-009, scope=function)
    TYPED_TEST(svf_rows_of, TheStageIsMadeFromRows) {
        using sample      = TypeParam;
        const auto rows   = lowpass_rows<sample>().with_ramp_frames(480);
        const auto design = svf_design<sample, 1>::from_rows(rows);
        const auto stage  = svf<sample, 2, 1>::from_rows(rows);
        const auto stated = svf<sample, 2, 1>::from_rows(rows, stage_latency{4.0f, 1.0f});
        ASSERT_TRUE(design && stage && stated);
        EXPECT_EQ(stage->design().rows(), design->rows());
        EXPECT_EQ(stage->design().ramp_frames(), 480U);
        expect_same_numbers(stage->design(), *design);
        EXPECT_EQ(stated->latency().nominal, 4.0f);
        EXPECT_EQ(stated->latency().deviation, 1.0f);
        const auto wrong = svf<sample, 2, 1>::from_rows(rows.with_band(static_cast<latency_band>(5)));
        EXPECT_FALSE(wrong.has_value());
        EXPECT_EQ(wrong.error(), status::invalid_argument);
    }

    // The rows, the reference and the stated latency are in the type the designer works in; the link-stage gate's
    // probe svf_rows holds an image of it to no software double.
    // @relation(CAT-SVF-ROWS-010, scope=function)
    TEST(svf_rows, AFloatDesignIsMadeInFloat) {
        static_assert(std::is_same<decltype(svf_rows<float, 2>::rows)::value_type::value_type, float>::value, "rows");
        static_assert(std::is_same<decltype(svf_rows<float, 2>::reference_frequency), float>::value, "its reference");
        static_assert(std::is_same<svf_rows<q31, 2>::real, float>::value, "a fixed-point filter's");
        static_assert(std::is_same<svf_rows<double, 2>::real, double>::value, "and double's in double");
        const auto design = svf_design<float, 2>::from_rows(
            svf_rows<float, 2>{}.with_rows({{{0.02f, 0.5f, 1.0f, 0.5f, 0.0f}, {0.08f, 2.0f, 1.0f, -1.0f, 0.0f}}}));
        ASSERT_TRUE(design.has_value());
        EXPECT_EQ(design->rows()[0][0], 0.02f);
        EXPECT_EQ(design->rows()[1][3], -1.0f);
    }

    /// Rows of two sections for the i-th try: of any bits, of any size, or near a stage's.
    template <typename S>
    svf_rows<S, 2> any_rows(rows_support::words& w, int i) {
        using real     = real_of<S>;
        const auto any = [&w] {
            return std::is_same<real, double>::value ? static_cast<real>(w.any()) : static_cast<real>(w.any_float());
        };
        svf_rows<S, 2> rows{};
        for (auto& r : rows.rows) {
            for (std::size_t j = 0; j < 5; ++j) {
                if (i % 3 == 0) {
                    r[j] = any();
                }
                else if (j < 2) {
                    r[j] = static_cast<real>(std::exp(w.between(-4.0, 3.0)));
                }
                else {
                    r[j] = static_cast<real>(std::exp(w.between(-30.0, 30.0) * (i % 3 == 1 ? 1.0 : 0.02))
                                             * w.between(-1.0, 1.0));
                }
            }
        }
        rows.reference_frequency = i % 5 == 0 ? any() : static_cast<real>(w.between(0.0, 0.5));
        rows.band                = static_cast<latency_band>(w.next() % (i % 7 == 0 ? 4U : 2U));
        return rows;
    }

    // Rows of any bits, and rows near a stage's: the program stands, a design that is made states finite numbers
    // and a tail a chain holds, and one that is not says which of the two it is.
    // @relation(CAT-SVF-ROWS-004, CAT-SVF-ROWS-005, CAT-SVF-ROWS-006, scope=function)
    TYPED_TEST(svf_rows_of, AnyBitsMakeADesignOrAStatus) {
        using sample                = TypeParam;
        constexpr int       k_tries = rows_support::draws(k_fixed<sample> ? 300 : 2000);
        rows_support::words w(0x2545F4914F6CDD1DU);
        int                 made    = 0;
        int                 invalid = 0;
        int                 outside = 0;
        for (int i = 0; i < k_tries; ++i) {
            const svf_rows<sample, 2> rows   = any_rows<sample>(w, i);
            const auto                design = svf_design<sample, 2>::from_rows(rows);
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
            EXPECT_LT(design->flush_residue(), 1.0f);
            const auto chain = svf<sample, 1, 2>(*design)
                               | svf<sample, 1, 1>(*svf_design<sample, 1>::from_rows(svf_rows<sample, 1>{}));
            EXPECT_GE(chain.tail_frames(), design->tail_frames());
        }
        EXPECT_EQ(made + invalid + outside, k_tries);
        EXPECT_GT(made, k_tries / 20);
        EXPECT_GT(invalid, k_tries / 20);
        EXPECT_GT(outside, k_tries / 20);
    }

    // A limit: a double design whose tail no chain could sum does not come back.
    // @relation(CAT-SVF-ROWS-011, scope=function)
    TEST(svf_rows, ATailPastTheLimitDoesNotComeBack) {
        const auto spec  = svf_spec<double>{}.with_frequency(1e-5).with_q(90.0);
        const auto sharp = svf_design<double, 1>::from_spec(spec);
        ASSERT_TRUE(sharp.has_value());
        EXPECT_GE(sharp->tail_frames(), std::size_t{1} << 31U);
        EXPECT_TRUE(is_status<double>(rows_as_designed<double, 1>(spec), status::out_of_range));
        EXPECT_TRUE((svf_design<double, 1>::from_rows(rows_as_designed<double, 1>(spec.with_q(30.0))).has_value()));
    }

} // namespace
