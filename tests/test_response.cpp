/// @file test_response.cpp
/// @brief A design read at a frequency (include/catenae/response.h): a biquad's, a state-variable
/// filter's, a ramped filter's, a gain's and a controlled filter's, against their held words in
/// long double.
//
// Copyright 2026 Timothy Place

#include <algorithm>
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
#include "catenae/gain.h"
#include "catenae/loudness_design.h"
#include "catenae/ramped_biquad.h"
#include "catenae/response.h"
#include "catenae/svf.h"
#include "catenae/svf_controlled_design.h"
#include "catenae/svf_design.h"
#include "response_support.h"

namespace {

    using catenae::at_control;
    using catenae::biquad_numbers;
    using catenae::biquad_response;
    using catenae::biquad_spec;
    using catenae::complex;
    using catenae::group_delay_at;
    using catenae::in_series;
    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using catenae::response_at;
    using catenae::svf_response;
    using response_support::against_wide;
    using response_support::bits_of;
    using response_support::middle;
    using response_support::numbers;
    using response_support::reading_of;
    using response_support::section_words;
    using response_support::sections_of;
    using response_support::wide;
    using response_support::wide_complex;
    using response_support::wide_reading;

    template <typename T>
    class response_formats : public ::testing::Test {};
    using formats = ::testing::Types<float, double, q15, q31, q4_27>;
    TYPED_TEST_SUITE(response_formats, formats, );

    template <typename T>
    class response_readings : public ::testing::Test {};
    using readings = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(response_readings, readings, );

    /// A design from one floating row, its numbers of no interest.
    template <typename S>
    constexpr catenae::biquad_design<S, 1> of_row(S b0, S b1, S b2, S a1, S a2) {
        return catenae::biquad_design<S, 1>::from_table({{{b0, b1, b2, a1, a2}}}, biquad_numbers{});
    }

    template <typename R>
    bool same_bits(const complex<R>& a, const complex<R>& b) {
        return bits_of(a.re) == bits_of(b.re) && bits_of(a.im) == bits_of(b.im);
    }

    /// How far readings are from their words, the worst over those taken: of the response, over the
    /// larger of its magnitude and a thousandth; of its level in decibels, where that is -20 dB or
    /// more and where it is from -60; of the delay, from -60 dB, over the larger of a frame and the
    /// delays it is the difference of, and over the larger of a frame and itself.
    struct errors {
        wide response = 0;
        wide level    = 0;
        wide low      = 0;
        wide delay    = 0;
        wide of_own   = 0;
        int  taken    = 0;

        template <typename R>
        void take(const complex<R>& h, R delay_read, const wide_reading& want, wide scale) {
            const wide_complex held = want.h * scale;
            const wide         size = std::abs(held);
            const wide_complex got(static_cast<wide>(h.re), static_cast<wide>(h.im));
            response = std::fmax(response, std::abs(got - held) / std::fmax(size, 1e-3L));
            if (size >= 1e-3L) {
                wide&      to   = size >= 0.1L ? level : low;
                const wide off  = std::fabs(20 * std::log10(std::abs(got) / size));
                to              = std::fmax(to, off);
                const wide late = std::fabs(static_cast<wide>(delay_read) - want.delay);
                delay           = std::fmax(delay, late / std::fmax(wide{1}, want.parts));
                of_own          = std::fmax(of_own, late / std::fmax(wide{1}, std::fabs(want.delay)));
            }
            ++taken;
        }
    };

    /// The frequencies a design of a corner at `corner` and a Q is read at.
    std::vector<double> read_at(double corner, double q) {
        std::vector<double> out = {0.0, 1e-4, 0.003, 0.02, 0.11, 0.25, 0.37, 0.49, 0.5};
        const double        up  = 1.0 + 0.5 / std::max(q, 1.0);
        for (const double part : {0.5, 0.97, 1.0, 1.01, 1.8, up, 1.0 / up, 0.5 + 0.5 * up, 2.0 / (1.0 + up)}) {
            if (corner * part < 0.5) {
                out.push_back(corner * part);
            }
        }
        return out;
    }

    template <typename R, typename Design>
    void take_all(const Design& design, const std::vector<section_words>& words, double corner, double q, wide scale,
                  errors& worst) {
        for (const double at : read_at(corner, q)) {
            const R f = static_cast<R>(at);
            worst.take(response_at(design, f), group_delay_at(design, f), reading_of(words, static_cast<wide>(f)),
                       scale);
        }
    }

    constexpr std::array<double, 5> k_corners = {0.002, 0.01, 0.07, 0.2, 0.45};

    /// Gains a shelf and a bell are read at: a tenth of a decibel has a zero beside each pole, and a
    /// delay that is a small difference of two large ones.
    constexpr std::array<double, 3> k_gains = {6.0, -16.0, 0.1};

    /// Every cookbook response at each corner, and Butterworths: read in R.
    template <typename S, typename R>
    errors biquads(std::initializer_list<double> qs) {
        errors worst;
        for (unsigned response = 0; response < 9; ++response) {
            for (const double corner : k_corners) {
                for (const double q : qs) {
                    for (const double gain : k_gains) {
                        const auto design = catenae::biquad_design<S, 1>::from_spec(
                            biquad_spec{static_cast<biquad_response>(response), corner, q, gain});
                        if (design.has_value() && (response >= 6 || gain > 1.0)) {
                            take_all<R>(*design, sections_of(*design), corner, q,
                                        std::ldexp(1.0L, design->gain_shift()), worst);
                        }
                    }
                }
            }
        }
        for (const double corner : k_corners) {
            const auto design = catenae::butterworth_design<S, 8>::from_spec(catenae::butterworth_spec{corner});
            if (design.has_value()) {
                take_all<R>(*design, sections_of(*design), corner, 2.0, std::ldexp(1.0L, design->gain_shift()), worst);
            }
        }
        const auto weighting = catenae::k_weighting_design<S>::from_spec(catenae::loudness_spec{48000.0});
        if (weighting.has_value()) {
            take_all<R>(*weighting, sections_of(*weighting), 997.0 / 48000.0, 1.0,
                        std::ldexp(1.0L, weighting->gain_shift()), worst);
        }
        return worst;
    }

    /// The ten state-variable responses at each corner, one section and two: read in R. A morph's
    /// positions are between its low-pass and its band-pass, its band-pass and its high-pass, its
    /// high-pass and its notch, where its numerator has no middle term, and past its notch.
    template <typename S, typename R>
    errors state_variables(std::initializer_list<double> qs) {
        using real = typename catenae::svf_spec<S>::real;
        errors     worst;
        const auto take = [&](const auto& design, double corner, double q) {
            if (design.has_value()) {
                take_all<R>(*design, sections_of(*design), corner, q, 1, worst);
            }
        };
        const auto read = [&](svf_response response, double gain, double position) {
            for (const double corner : k_corners) {
                for (const double q : qs) {
                    const auto spec = catenae::svf_spec<S>{}
                                          .with_response(response)
                                          .with_frequency(static_cast<real>(corner))
                                          .with_q(static_cast<real>(q))
                                          .with_gain_db(static_cast<real>(gain))
                                          .with_position(static_cast<real>(position));
                    take(catenae::svf_design<S, 1>::from_spec(spec), corner, q);
                    take(catenae::svf_design<S, 2>::from_spec(spec), corner, q);
                }
            }
        };
        for (const svf_response response : {svf_response::lowpass, svf_response::highpass, svf_response::bandpass,
                                            svf_response::notch, svf_response::allpass, svf_response::peak}) {
            read(response, 0.0, 0.0);
        }
        for (const svf_response response : {svf_response::bell, svf_response::low_shelf, svf_response::high_shelf}) {
            for (const double gain : k_gains) {
                read(response, gain, 0.0);
            }
        }
        for (const double position : {0.1, 0.3, 0.6, 0.7, 0.9}) {
            read(svf_response::morph, 0.0, position);
        }
        return worst;
    }

    // Read in double, a design in any format is its held words: every cookbook response, a
    // Butterworth of order 8 and the K-weighting, and the ten state-variable responses, at corners
    // from 0.002 to 0.45 of the rate and Qs to 30, shelves and bells from 0.1 dB.
    // @relation(CAT-RESPONSE-001, CAT-RESPONSE-002, scope=function)
    TYPED_TEST(response_formats, InDoubleADesignReadsAsTheWordsItHolds) {
        using sample       = TypeParam;
        const errors rows  = biquads<sample, double>({0.3, 0.7071067811865476, 4.0, 30.0});
        const errors words = state_variables<sample, double>({0.3, 0.7071067811865476, 4.0, 30.0});
        std::printf("in double: %d readings of biquads within %.3Lg, their delay %.3Lg of its parts and %.3Lg of "
                    "itself; %d of state-variable filters within %.3Lg, their delay %.3Lg and %.3Lg\n",
                    rows.taken, rows.response, rows.delay, rows.of_own, words.taken, words.response, words.delay,
                    words.of_own);
        EXPECT_GT(rows.taken, 1000);
        EXPECT_GT(words.taken, 1000);
        // Where long double is double the sums held against lose what a reading's compensated ones keep.
        const wide bound = against_wide(1e-10L, 1e-8L);
        EXPECT_LT(rows.response, bound);
        EXPECT_LT(rows.delay, bound);
        EXPECT_LT(words.response, bound);
        EXPECT_LT(words.delay, bound);
    }

    // A limit: read in float, a design of a Q to 10 is its words to 0.0005 dB from -20 dB up, and its
    // delay to 5e-5 of the delays it is the difference of; one of a Q to 90 to 0.004 dB and 1.5e-4.
    // Below -20 dB a reading beside a zero is coarser.
    // @relation(CAT-RESPONSE-017, scope=function)
    TYPED_TEST(response_formats, InFloatADesignReadsToSinglePrecision) {
        using sample        = TypeParam;
        const errors rows   = biquads<sample, float>({0.1, 0.5, 0.7071067811865476, 2.0, 10.0});
        const errors words  = state_variables<sample, float>({0.1, 0.5, 0.7071067811865476, 2.0, 10.0});
        const errors sharp  = biquads<sample, float>({30.0, 60.0, 90.0});
        const errors narrow = state_variables<sample, float>({30.0, 60.0, 90.0});
        std::printf("in float, Q to 10: biquads' levels within %.3Lg dB, %.3Lg below -20 dB, their delay %.3Lg of its "
                    "parts and %.3Lg of itself; state-variable filters' %.3Lg, %.3Lg, %.3Lg, %.3Lg\n",
                    rows.level, rows.low, rows.delay, rows.of_own, words.level, words.low, words.delay, words.of_own);
        std::printf("in float, Q 30 to 90: %.3Lg, %.3Lg, %.3Lg, %.3Lg; %.3Lg, %.3Lg, %.3Lg, %.3Lg\n", sharp.level,
                    sharp.low, sharp.delay, sharp.of_own, narrow.level, narrow.low, narrow.delay, narrow.of_own);
        EXPECT_LT(std::fmax(rows.level, words.level), 5e-4L);
        EXPECT_LT(std::fmax(rows.low, words.low), 0.05L);
        EXPECT_LT(std::fmax(rows.delay, words.delay), 5e-5L);
        EXPECT_LT(std::fmax(sharp.level, narrow.level), 4e-3L);
        EXPECT_LT(std::fmax(sharp.low, narrow.low), 0.4L);
        EXPECT_LT(std::fmax(sharp.delay, narrow.delay), 1.5e-4L);
    }

    /// Readings of designs drawn: in float, of Qs to 10, of 30 to 90, and of a morph just past its notch;
    /// and in double, of Qs to 30.
    struct drawn {
        std::array<errors, 3> single;
        errors                whole;

        /// A design's at six frequencies drawn, near its corner and anywhere: those in float into `to`.
        template <typename Design>
        void take(numbers& draw, const Design& design, double corner, double q, wide scale, errors& to) {
            const auto words = sections_of(design);
            for (int i = 0; i < 6; ++i) {
                const double wide_of =
                    corner * (1.0 + (draw.next() - 0.5) * 4.0 / q * std::pow(10.0, -3.0 * draw.next()));
                const double at = i % 2 == 0 ? wide_of : 0.5 * std::pow(1e-4, draw.next());
                if (at > 0.0 && at < 0.5) {
                    const auto f = static_cast<float>(at);
                    to.take(response_at(design, f), group_delay_at(design, f), reading_of(words, static_cast<wide>(f)),
                            scale);
                    if (q <= 30.0) {
                        whole.take(response_at(design, at), group_delay_at(design, at),
                                   reading_of(words, static_cast<wide>(at)), scale);
                    }
                }
            }
        }
    };

    template <typename S>
    drawn read_drawn() {
        using real = typename catenae::svf_spec<S>::real;
#if defined(CATENAE_TEST_EMULATED)
        const int count = 300;
#else
        const int count = 6000;
#endif
        numbers draw(29);
        drawn   out;
        for (int i = 0; i < count; ++i) {
            const bool   sharp  = i % 2 == 1;
            const double corner = 0.002 * std::pow(225.0, draw.next());
            const double q      = sharp ? 30.0 * std::pow(3.0, draw.next()) : 0.1 * std::pow(100.0, draw.next());
            const double gain   = (draw.next() < 0.5 ? -0.1 : 0.1) * std::pow(180.0, draw.next());
            const double place  = draw.next();
            errors&      to     = out.single[sharp ? 1 : 0];
            const auto   rows   = catenae::biquad_design<S, 1>::from_spec(
                biquad_spec{static_cast<biquad_response>(i % 9), corner, q, gain});
            if (rows.has_value()) {
                out.take(draw, *rows, corner, q, std::ldexp(1.0L, rows->gain_shift()), to);
            }
            const auto kind  = static_cast<svf_response>(i / 2 % 10);
            const auto words = catenae::svf_design<S, 1>::from_spec(catenae::svf_spec<S>{}
                                                                        .with_response(kind)
                                                                        .with_frequency(static_cast<real>(corner))
                                                                        .with_q(static_cast<real>(q))
                                                                        .with_gain_db(static_cast<real>(gain))
                                                                        .with_position(static_cast<real>(place)));
            if (words.has_value()) {
                out.take(draw, *words, corner, q, 1, kind == svf_response::morph && place > 0.75 ? out.single[2] : to);
            }
        }
        return out;
    }

    // The same over designs and frequencies drawn and not listed, which a list's round numbers are
    // kinder than; and its exception: a morph a hair past its notch has a middle term that is what is
    // left of two products, and a delay off by up to a tenth.
    // @relation(CAT-RESPONSE-017, CAT-RESPONSE-001, CAT-RESPONSE-002, scope=function)
    TYPED_TEST(response_formats, DrawnDesignsReadAsTheirWords) {
        const drawn                  worst  = read_drawn<TypeParam>();
        const std::array<errors, 3>& single = worst.single;
        const errors&                whole  = worst.whole;
        for (const errors& e : single) {
            std::printf("drawn, in float: %d, levels within %.3Lg dB, %.3Lg below -20 dB, the delay %.3Lg of its parts "
                        "and %.3Lg of itself\n",
                        e.taken, e.level, e.low, e.delay, e.of_own);
        }
        std::printf("drawn, in double, Qs to 30: within %.3Lg, the delay %.3Lg of its parts and %.3Lg of itself\n",
                    whole.response, whole.delay, whole.of_own);
        EXPECT_LT(single[0].level, 5e-4L);
        EXPECT_LT(single[0].low, 0.05L);
        EXPECT_LT(single[0].delay, 5e-5L);
        EXPECT_LT(single[1].level, 4e-3L);
        EXPECT_LT(single[1].low, 0.4L);
        EXPECT_LT(single[1].delay, 1.5e-4L);
        EXPECT_LT(single[2].level, 4e-3L);
        EXPECT_LT(single[2].delay, 0.1L);
        EXPECT_LT(whole.response, against_wide(1e-10L, 1e-8L));
        EXPECT_LT(whole.delay, against_wide(1e-10L, 1e-7L));
    }

    // A limit: below -60 dB a morph just past its notch is its middle term, what is left of two products, and
    // its delay in float can be many times its parts off; in double it is the words' own.
    // @relation(CAT-RESPONSE-017, CAT-RESPONSE-002, scope=function)
    TEST(response, AMorphsDelayFarDownItsNotchIsCoarseInFloat) {
        const auto morph = catenae::svf_design<q31, 1>::from_spec(catenae::svf_spec<q31>{}
                                                                      .with_response(svf_response::morph)
                                                                      .with_frequency(0.0504866855f)
                                                                      .with_q(0.145310311f)
                                                                      .with_position(0.754428949f));
        ASSERT_TRUE(morph.has_value());
        const float        f     = 0.0509301722f;
        const wide_reading want  = reading_of(sections_of(*morph), static_cast<wide>(f));
        const float        read  = group_delay_at(*morph, f);
        const double       level = response_support::decibels(std::abs(want.h));
        std::printf("a q31 morph past its notch at %.1f dB: a delay of %.6Lg, read %.6g in float\n", level, want.delay,
                    static_cast<double>(read));
        EXPECT_LT(level, -90.0);
        EXPECT_NEAR(static_cast<double>(want.delay), -47.5, 0.1);
        EXPECT_NEAR(static_cast<double>(read), -733.0, 1.0);
        EXPECT_NEAR(group_delay_at(*morph, static_cast<double>(f)), static_cast<double>(want.delay), 1e-4);
    }

    // A delay that is a small difference of two large ones has few digits in float: a shelf of a tenth of
    // a decibel at a Q of 90 has one a thousandth of its parts or less, and reads it half a frame off.
    // @relation(CAT-RESPONSE-017, scope=function)
    TYPED_TEST(response_formats, ASmallDelayOfLargePartsIsCoarseInFloat) {
        const auto shelf =
            catenae::biquad_design<TypeParam, 1>::from_spec({biquad_response::high_shelf, 0.002, 90.0, 0.1});
        if (shelf.has_value()) {
            const wide_reading want = reading_of(sections_of(*shelf), static_cast<wide>(0.002f));
            const wide         off  = std::fabs(static_cast<wide>(group_delay_at(*shelf, 0.002f)) - want.delay);
            std::printf("a shelf of 0.1 dB at a Q of 90: a delay of %.6Lg of parts of %.6Lg, read %.3Lg off\n",
                        want.delay, want.parts, off);
            EXPECT_GT(want.parts, 1e4L);
            EXPECT_LT(off, 1.5e-4L * want.parts);
            EXPECT_NEAR(static_cast<double>(group_delay_at(*shelf, static_cast<double>(0.002f))),
                        static_cast<double>(want.delay), 1e-4);
        }
    }

    /// How many of a list's designs were made, and how many state a nominal latency that is not the
    /// reading at the reference, bit for bit.
    struct nominals {
        int made  = 0;
        int moved = 0;

        /// One design more, its reference in the type its designer reads in.
        template <typename Design, typename R>
        void take(const Design& design, R reference) {
            ++made;
            moved += bits_of(static_cast<float>(group_delay_at(design, reference))) != bits_of(design.latency().nominal)
                         ? 1
                         : 0;
        }
    };

    /// Both families' responses of the number `i` at a corner and a Q.
    template <typename S>
    void take_nominals(unsigned i, double corner, double q, nominals& all) {
        using real          = typename catenae::svf_spec<S>::real;
        const auto response = static_cast<biquad_response>(i);
        const auto design   = catenae::biquad_design<S, 1>::from_spec({response, corner, q, 6.0});
        const bool band     = response == biquad_response::bandpass_skirt || response == biquad_response::bandpass_peak;
        if (design.has_value()) {
            all.take(*design, response == biquad_response::highpass ? 0.5 : (band ? corner : 0.0));
        }
        const auto kind  = static_cast<svf_response>(i);
        const auto state = catenae::svf_design<S, 1>::from_spec(catenae::svf_spec<S>{}
                                                                    .with_response(kind)
                                                                    .with_frequency(static_cast<real>(corner))
                                                                    .with_q(static_cast<real>(q))
                                                                    .with_gain_db(static_cast<real>(6)));
        if (state.has_value()) {
            all.take(*state, kind == svf_response::highpass
                                 ? static_cast<real>(0.5)
                                 : (kind == svf_response::bandpass ? static_cast<real>(corner) : real{0}));
        }
    }

    // A design's nominal latency is what group_delay_at() gives at its reference, bit for bit: a
    // biquad's in double, a state-variable filter's in its designer's type.
    // @relation(CAT-RESPONSE-008, scope=function)
    TYPED_TEST(response_formats, TheNominalIsTheReadingAtTheReference) {
        using sample = TypeParam;
        nominals all;
        for (unsigned i = 0; i < 9; ++i) {
            for (const double corner : k_corners) {
                for (const double q : {0.3, 0.7071067811865476, 8.0}) {
                    take_nominals<sample>(i, corner, q, all);
                }
            }
        }
        const auto steep = catenae::butterworth_design<sample, 4>::from_spec(catenae::butterworth_spec{0.1});
        ASSERT_TRUE(steep.has_value());
        all.take(*steep, 0.0);
        const auto weighting = catenae::k_weighting_design<sample>::from_spec(catenae::loudness_spec{48000.0});
        if (weighting.has_value()) {
            all.take(*weighting, 997.0 / 48000.0);
        }
        EXPECT_GT(all.made, 150);
        EXPECT_EQ(all.moved, 0);
    }

    // The reader is a constant expression in both types, and reads a design made at compile time:
    // a first-order low-pass of gain 1 at DC, 0 at Nyquist and a pole at 1/2, whose delay is a
    // frame and a half at DC.
    // @relation(CAT-RESPONSE-003, scope=function)
    TEST(response, AReadingIsAConstantExpression) {
        constexpr auto lowpass = of_row<float>(0.25f, 0.25f, 0.0f, -0.5f, 0.0f);
        static_assert(response_at(lowpass, 0.0f).re >= 1.0f && response_at(lowpass, 0.0f).re <= 1.0f);
        static_assert(response_at(lowpass, 0.5).re <= 0.0 && response_at(lowpass, 0.5).re >= 0.0);
        static_assert(group_delay_at(lowpass, 0.0) > 1.4999999 && group_delay_at(lowpass, 0.0) < 1.5000001);
        constexpr catenae::gain_design<q31> half{std::int32_t{1} << 26, 0};
        static_assert(response_at(half, 0.1f).re >= 0.5f && response_at(half, 0.1f).re <= 0.5f);
        constexpr auto both = in_series(response_at(lowpass, 0.0f), response_at(half, 0.0f));
        static_assert(both.re >= 0.5f && both.re <= 0.5f);
        static_assert(std::is_same<decltype(response_at(lowpass, 0.1f)), complex<float>>::value
                          && std::is_same<decltype(response_at(lowpass, 0.1)), complex<double>>::value
                          && std::is_same<decltype(group_delay_at(lowpass, 0.1f)), float>::value,
                      "a reading is in the frequency's type");
        // The same bits where it runs as where it is compiled.
        constexpr complex<float> compiled = response_at(lowpass, 0.173f);
        volatile float           f        = 0.173f;
        EXPECT_TRUE(same_bits(compiled, response_at(lowpass, static_cast<float>(f))));
    }

    /// Every kind of design the reader takes, one each, for what is asked of them all.
    template <typename S, typename F>
    void each_design(const F& check) {
        using real      = typename catenae::svf_spec<S>::real;
        const auto rows = catenae::biquad_design<S, 1>::from_spec(
            biquad_spec{}.with_response(biquad_response::peaking).with_frequency(0.07).with_gain_db(6.0));
        const auto words = catenae::svf_design<S, 2>::from_spec(
            catenae::svf_spec<S>{}.with_response(svf_response::highpass).with_frequency(static_cast<real>(0.07)));
        ASSERT_TRUE(rows.has_value() && words.has_value());
        check([&](auto f) { return response_at(*rows, f); }, [&](auto f) { return group_delay_at(*rows, f); });
        check([&](auto f) { return response_at(*words, f); }, [&](auto f) { return group_delay_at(*words, f); });
        const catenae::ramped_biquad_design<S, 1> ramped{*rows, 64};
        check([&](auto f) { return response_at(ramped, f); }, [&](auto f) { return group_delay_at(ramped, f); });
        const catenae::gain_design<S> level{static_cast<typename catenae::gain_design<S>::level_type>(3), 0};
        check([&](auto f) { return response_at(level, f); }, [&](auto f) { return group_delay_at(level, f); });
        std::array<typename catenae::fir_design<S, 3, catenae::fir_phase::any>::coefficient_type, 3> taps{};
        taps[0]        = catenae::sample_traits<catenae::storage_t<S>>::make_coeff(0.5);
        taps[1]        = catenae::sample_traits<catenae::storage_t<S>>::make_coeff(0.25);
        taps[2]        = catenae::sample_traits<catenae::storage_t<S>>::make_coeff(0.125);
        const auto fir = catenae::fir_design<S, 3, catenae::fir_phase::any>::from_table(taps, {0.0f, 1.0f});
        check([&](auto f) { return response_at(fir, f); }, [&](auto f) { return group_delay_at(fir, f); });
        using controlled = catenae::svf_controlled_design<S, 1>;
        const auto moved =
            controlled::from_spec(catenae::svf_spec<S>{}.with_frequency(static_cast<real>(0.02)),
                                  catenae::svf_control_range<S>{static_cast<real>(0.01), static_cast<real>(0.2)});
        ASSERT_TRUE(moved.has_value());
        const auto c = at_control(moved->rest());
        check([&](auto f) { return response_at(*moved, c, f); }, [&](auto f) { return group_delay_at(*moved, c, f); });
    }

    // A frequency outside 0 to 1/2 reads as the one it is equal to on the circle: a whole number of
    // cycles away the same bits, at its negative the conjugate, and just past 1/2 what is just under.
    // @relation(CAT-RESPONSE-004, scope=function)
    TYPED_TEST(response_readings, AFrequencyIsFolded) {
        using real = TypeParam;
        each_design<float>([](const auto& response, const auto& delay) {
            for (const real f : {static_cast<real>(0.125), static_cast<real>(0.3125), static_cast<real>(0.4375)}) {
                const complex<real> here = response(f);
                for (const real whole : {real{1}, real{-1}, real{64}, real{-3}}) {
                    EXPECT_TRUE(same_bits(response(f + whole), here));
                    EXPECT_EQ(bits_of(delay(f + whole)), bits_of(delay(f)));
                }
                for (const real mirrored : {-f, real{1} - f}) {
                    EXPECT_EQ(bits_of(response(mirrored).re), bits_of(here.re));
                    EXPECT_EQ(response(mirrored).im, -here.im);
                    EXPECT_EQ(bits_of(delay(mirrored)), bits_of(delay(f)));
                }
            }
            const real past = std::nextafter(static_cast<real>(0.5), real{1});
            EXPECT_NEAR(response(past).re, response(static_cast<real>(0.5)).re, static_cast<real>(1e-5));
            EXPECT_EQ(bits_of(response(static_cast<real>(1e30)).re), bits_of(response(real{0}).re));
        });
        // A float sweep whose end rounds past a half reads Nyquist.
        const auto lowpass = of_row<float>(0.25f, 0.25f, 0.0f, -0.5f, 0.0f);
        EXPECT_LT(std::fabs(response_at(lowpass, 0.500000119f).re), 1e-6f);
    }

    // A frequency that is not finite reads as a response and a delay that are not numbers, in
    // every kind of design, and reaches no check.
    // @relation(CAT-RESPONSE-005, scope=function)
    TYPED_TEST(response_formats, AFrequencyThatIsNotFiniteReadsAsNotANumber) {
        using sample = TypeParam;
        each_design<sample>([](const auto& response, const auto& delay) {
            for (const float f : {std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(),
                                  std::numeric_limits<float>::quiet_NaN()}) {
                EXPECT_TRUE(std::isnan(response(f).re) && std::isnan(response(f).im) && std::isnan(delay(f)));
                const auto d = static_cast<double>(f);
                EXPECT_TRUE(std::isnan(response(d).re) && std::isnan(response(d).im) && std::isnan(delay(d)));
            }
            EXPECT_FALSE(std::isnan(response(std::numeric_limits<float>::max()).re));
            EXPECT_FALSE(std::isnan(delay(std::numeric_limits<double>::max())));
        });
    }

    // On a zero of the circle the response is 0 and the delay the limit beside it: a first-order
    // high-pass at DC, a low-pass at Nyquist, a notch at its centre.
    // @relation(CAT-RESPONSE-006, scope=function)
    TYPED_TEST(response_readings, OnAZeroTheDelayIsItsLimit) {
        using real = TypeParam;
        // (1 - z^-1) / (1 - z^-1 / 2): the numerator's half a frame, the denominator's -1.
        const auto highpass = of_row<real>(1, -1, 0, static_cast<real>(-0.5), 0);
        EXPECT_EQ(response_at(highpass, real{0}).re, real{0});
        EXPECT_EQ(response_at(highpass, real{0}).im, real{0});
        EXPECT_NEAR(group_delay_at(highpass, real{0}), static_cast<real>(1.5), static_cast<real>(1e-6));
        // Along the way to DC it is the same, as far down as the type goes.
        for (const real f : {static_cast<real>(1e-6), static_cast<real>(1e-12), static_cast<real>(1e-21),
                             static_cast<real>(1e-30), static_cast<real>(1e-37)}) {
            EXPECT_NEAR(group_delay_at(highpass, f), static_cast<real>(1.5), static_cast<real>(1e-6)) << f;
            EXPECT_NEAR(group_delay_at(highpass, -f), static_cast<real>(1.5), static_cast<real>(1e-6)) << f;
        }
        const auto lowpass = of_row<real>(1, 1, 0, static_cast<real>(0.5), 0);
        EXPECT_EQ(response_at(lowpass, static_cast<real>(0.5)).re, real{0});
        EXPECT_NEAR(group_delay_at(lowpass, static_cast<real>(0.5)), static_cast<real>(1.5), static_cast<real>(1e-6));
        // A notch at a quarter of the rate, its zeros on the circle: what its poles leave, 1 less 9/19.
        const auto notch = of_row<real>(1, 0, 1, 0, static_cast<real>(0.81));
        const real there = group_delay_at(notch, static_cast<real>(0.25));
        EXPECT_NEAR(there, static_cast<real>(1.0 + 2 * 0.81 / 0.19), static_cast<real>(1e-5));
        EXPECT_LT(std::fabs(response_at(notch, static_cast<real>(0.25)).re), static_cast<real>(1e-5));
        for (const real away : {static_cast<real>(1e-7), static_cast<real>(1e-5)}) {
            EXPECT_NEAR(group_delay_at(notch, static_cast<real>(0.25) + away), there, static_cast<real>(2e-3));
        }
    }

    /// A row's numerator alone, and its delay in long double at the tangents within `part` of f's:
    /// whether `got` is among them, each allowed `allowed` of
    /// itself.
    bool among_the_words(const std::array<wide, 3>& n, wide f, wide part, wide allowed, wide got) {
        const wide x =
            f <= 0.25L ? std::tan(response_support::k_pi * f) : 1 / std::tan(response_support::k_pi * (0.5L - f));
        const auto delay = [&n](wide t) { return -response_support::delay_of(n, t, 1) * (1 + t * t); };
        wide       low   = delay(x);
        wide       high  = low;
        const auto take  = [&](wide t) {
            low  = std::fmin(low, delay(t));
            high = std::fmax(high, delay(t));
        };
        for (int i = -8; i <= 8; ++i) {
            take(x * (1 + part * static_cast<wide>(i) / 8));
        }
        // The spike of a pair of zeros, where it is as near as that.
        const wide at = n[0] / n[2] > 0 ? std::sqrt(n[0] / n[2]) : wide{0};
        if (std::fabs(at - std::fabs(x)) <= part * at) {
            take(at);
        }
        const wide room = allowed * std::fmax(wide{1}, std::fmax(std::fabs(low), std::fabs(high)));
        return got >= low - room && got <= high + room;
    }

    // A zero beside the circle has the delay its words have and no limit. A notch whose b2 is one
    // step under its b0 has a delay of -3.02e7 at its centre, where a reader that took the limit
    // there read 9.53; and over rows whose zeros are from 1e-1 to an epsilon of the circle, on either
    // side of it, read from far to on top of them, every reading in float is the words' delay at a
    // tangent within 6 epsilons of the one asked for. In double the zeros go as near as what long double
    // can tell apart.
    // @relation(CAT-RESPONSE-007, CAT-RESPONSE-018, CAT-RESPONSE-KERNEL-004, scope=function)
    TYPED_TEST(response_readings, BesideAZeroTheDelayIsTheWords) {
        using real      = TypeParam;
        const auto near = of_row<float>(0.9f, 0.0f, std::nextafterf(0.9f, 0.0f), 0.0f, 0.81f);
        const real read = group_delay_at(near, static_cast<real>(0.25));
        std::printf("a notch at 0.25 whose b2 is a step under b0: %.9g frames\n", static_cast<double>(read));
        EXPECT_NEAR(static_cast<double>(read), -3.02e7, 0.005e7);
        numbers        draw(7);
        constexpr bool single  = std::is_same<real, float>::value;
        const double   nearest = single ? 1.2e-7 : static_cast<double>(against_wide(1e-12L, 1e-6L));
        const wide     part    = 6 * static_cast<wide>(std::numeric_limits<real>::epsilon());
        const wide     allowed = single ? part : against_wide(1e-5L, 1e-4L);
        int            past    = 0;
        wide           most    = 0;
#if defined(CATENAE_TEST_EMULATED)
        const int count = 4000;
#else
        const int count = 200000;
#endif
        for (int i = 0; i < count; ++i) {
            const double exponent = std::log10(nearest);
            const double zero     = i % 2 == 0 ? 0.5 * draw.next() : std::pow(10.0, -4.0 + 3.6 * draw.next());
            const double inside   = std::pow(10.0, -1.0 + (exponent + 1.0) * draw.next());
            const double radius   = i % 3 == 0 ? 1.0 + inside : 1.0 - inside;
            const double b0       = 0.1 + 2.0 * draw.next();
            const auto   c0       = static_cast<real>(b0);
            const auto   c1       = static_cast<real>(-2.0 * b0 * radius * std::cos(2.0 * 3.141592653589793 * zero));
            const auto   c2       = static_cast<real>(b0 * radius * radius);
            const double off      = std::pow(10.0, exponent * 1.2 * draw.next());
            const auto   f        = static_cast<real>(zero * (i % 5 < 3 ? 1.0 + off : 1.0 - off));
            if (!(f > real{0} && f < static_cast<real>(0.5))) {
                continue;
            }
            const auto design = of_row<real>(c0, c1, c2, 0, 0);
            const real got    = group_delay_at(design, f);
            const auto words  = sections_of(design);
            most              = std::fmax(most, std::fabs(static_cast<wide>(got)));
            // Less the frame of the denominator of 1, (1 + s)^2.
            past += !among_the_words(words[0].n, static_cast<wide>(f), part, allowed, static_cast<wide>(got) - 1);
        }
        std::printf("numerators beside the circle in %s: %d read, %d outside, the largest delay %.3Lg frames\n",
                    single ? "float" : "double", count, past, most);
        EXPECT_EQ(past, 0);
        EXPECT_GT(most, 1e-3L / static_cast<wide>(nearest));
    }

    // A ramped filter's design is read as the filter it goes to, whatever its length.
    // @relation(CAT-RESPONSE-009, scope=function)
    TYPED_TEST(response_formats, ARampedDesignReadsAsItsFilter) {
        using sample    = TypeParam;
        const auto goal = catenae::butterworth_design<sample, 4>::from_spec(catenae::butterworth_spec{0.1});
        ASSERT_TRUE(goal.has_value());
        for (const std::uint32_t frames : {0u, 480u}) {
            const catenae::ramped_biquad_design<sample, 2> design{*goal, frames};
            for (const double f : {0.0, 0.03, 0.1, 0.31, 0.5}) {
                EXPECT_TRUE(same_bits(response_at(design, f), response_at(*goal, f)));
                EXPECT_EQ(bits_of(group_delay_at(design, f)), bits_of(group_delay_at(*goal, f)));
                const auto single = static_cast<float>(f);
                EXPECT_TRUE(same_bits(response_at(design, single), response_at(*goal, single)));
            }
        }
    }

    // A gain is its level at every frequency, with no delay: in fixed point its Q4.27 word.
    // @relation(CAT-RESPONSE-010, scope=function)
    TEST(response, AGainReadsAsItsLevel) {
        const catenae::gain_design<float> half{-0.5f, 100};
        const catenae::gain_design<q15>   word{-(std::int32_t{3} << 26), 0};
        for (const double f : {0.0, 0.1, 0.5}) {
            EXPECT_EQ(response_at(half, f).re, -0.5);
            EXPECT_EQ(response_at(half, f).im, 0.0);
            EXPECT_EQ(group_delay_at(half, f), 0.0);
            EXPECT_EQ(response_at(word, static_cast<float>(f)).re, -1.5f);
            EXPECT_EQ(group_delay_at(word, static_cast<float>(f)), 0.0f);
        }
    }

    // Two stages of a chain do what in_series() says of their designs: the product of the responses,
    // and the delays added.
    // @relation(CAT-RESPONSE-011, scope=function)
    TEST(response, InSeriesIsWhatAChainDoes) {
        const auto cut  = catenae::biquad_design<double, 1>::from_spec({biquad_response::highpass, 0.02, 0.9, 0.0});
        const auto lift = catenae::svf_design<double, 1>::from_spec(
            catenae::svf_spec<double>{}.with_response(svf_response::bell).with_frequency(0.11).with_gain_db(9.0));
        ASSERT_TRUE(cut.has_value() && lift.has_value());
        const auto strip =
            catenae::biquad<double, 1, 1>(*cut) | catenae::svf<double, 1, 1>(*lift) | catenae::gain<double, 1>(-0.5, 0);
        std::vector<double> in(4096, 0.0);
        std::vector<double> out(in.size());
        in[0] = 1.0;
        typename decltype(strip)::state     st{};
        typename decltype(strip)::workspace ws{};
        strip.reset(st);
        static_cast<void>(strip.process(st, ws, in, out));
        for (const double f : {0.003, 0.02, 0.11, 0.3}) {
            std::complex<double> sum = 0.0;
            for (std::size_t n = 0; n < out.size(); ++n) {
                sum += out[n] * std::polar(1.0, -2.0 * 3.141592653589793 * std::fmod(f * static_cast<double>(n), 1.0));
            }
            const complex<double> read = in_series(in_series(response_at(*cut, f), response_at(*lift, f)),
                                                   response_at(strip.stage<2>().design(), f));
            EXPECT_NEAR(read.re, sum.real(), 1e-9) << f;
            EXPECT_NEAR(read.im, sum.imag(), 1e-9) << f;
        }
        const complex<float> j = {0.0f, 1.0f};
        EXPECT_EQ(in_series(j, j).re, -1.0f);
        EXPECT_EQ(in_series(j, complex<float>{2.0f, 3.0f}).im, 2.0f);
    }

    /// The fixed design a controlled one runs with its control held at c: its rows with the g of the
    /// control's fit, and a shelf's factor.
    template <typename S, std::size_t Sections>
    catenae::svf_design<S, Sections> held_at(const catenae::svf_controlled_design<S, Sections>&                 design,
                                             typename catenae::svf_controlled_design<S, Sections>::control_type c) {
        auto rows = design.design().rows();
        for (auto& row : rows) {
            if constexpr (catenae::format_traits<S>::is_fixed_point) {
                row[0] = catenae::detail::svf_times_factor(catenae::detail::svf_fit_g_q26(c), design.factor());
            }
            else {
                row[0] = catenae::svf_fit_g(c) * design.factor();
            }
        }
        return catenae::svf_design<S, Sections>::from_table(rows, design.numbers(), 0);
    }

    // A controlled filter read at a control is the designed filter with the g of that control, bit
    // for bit; outside the range at its nearer end, and a control that is not a number at the lowest;
    // and its stage, its control held there, does what is read.
    // @relation(CAT-RESPONSE-012, scope=function)
    TYPED_TEST(response_formats, AControlledDesignIsReadAtAControl) {
        using sample     = TypeParam;
        using real       = typename catenae::svf_spec<sample>::real;
        using controlled = catenae::svf_controlled_design<sample, 1>;
        using control    = typename controlled::control_type;
        const auto as    = [](double c) {
            return static_cast<control>(catenae::format_traits<sample>::is_fixed_point ? c * 2147483648.0 : c);
        };
        for (const svf_response response : {svf_response::lowpass, svf_response::highpass, svf_response::high_shelf}) {
            const auto design = controlled::from_spec(
                catenae::svf_spec<sample>{}
                    .with_response(response)
                    .with_frequency(static_cast<real>(0.05))
                    .with_gain_db(static_cast<real>(-6)),
                catenae::svf_control_range<sample>{static_cast<real>(0.01), static_cast<real>(0.2)});
            ASSERT_TRUE(design.has_value());
            for (const double c : {0.02, 0.1, 0.25, 0.4}) {
                const control value = std::min(std::max(as(c), design->lowest()), design->highest());
                const auto    fixed = held_at(*design, value);
                for (const double f : {0.0, 0.01, 0.06, 0.2, 0.5}) {
                    EXPECT_TRUE(same_bits(response_at(*design, at_control(value), f), response_at(fixed, f)));
                    EXPECT_EQ(bits_of(group_delay_at(*design, at_control(value), f)),
                              bits_of(group_delay_at(fixed, f)));
                    const auto single = static_cast<float>(f);
                    EXPECT_TRUE(same_bits(response_at(*design, at_control(value), single), response_at(fixed, single)));
                }
            }
            const auto at = [&](control c) { return response_at(*design, at_control(c), 0.03); };
            EXPECT_TRUE(same_bits(at(as(0.001)), at(design->lowest())));
            EXPECT_TRUE(same_bits(at(control{}), at(design->lowest())));
            EXPECT_TRUE(same_bits(at(as(0.9)), at(design->highest())));
            if constexpr (std::is_floating_point<control>::value) {
                EXPECT_TRUE(same_bits(at(std::numeric_limits<control>::quiet_NaN()), at(design->lowest())));
            }
            // The stage, its control constant.
            using stage = catenae::svf<sample, 1, 1, catenae::svf_control::frequency>;
            const stage filter(*design);
            for (const double c : {0.02, 0.1, 0.4}) {
                const control             value = std::min(std::max(as(c), design->lowest()), design->highest());
                typename stage::state     st{};
                typename stage::workspace ws{};
                std::vector<catenae::storage_t<sample>> in(4096);
                std::vector<catenae::storage_t<sample>> out(in.size());
                const std::vector<control>              held(in.size(), value);
                catenae::stage_traits<stage>::reset(filter, st);
                in[0] = static_cast<catenae::storage_t<sample>>(
                    std::ldexp(0.5, catenae::format_traits<sample>::fraction_bits));
                static_cast<void>(filter.run(st, ws, catenae::span<const catenae::storage_t<sample>>(in),
                                             catenae::span<catenae::storage_t<sample>>(out),
                                             catenae::span<const control>(held)));
                for (const double f : {0.01, 0.06, 0.2}) {
                    std::complex<double> sum = 0.0;
                    for (std::size_t n = 0; n < out.size(); ++n) {
                        sum += response_support::as_number<sample>(out[n])
                               * std::polar(2.0, -2.0 * 3.141592653589793 * std::fmod(f * static_cast<double>(n), 1.0));
                    }
                    const complex<double> read = response_at(*design, at_control(value), f);
                    const double          room = std::is_same<sample, q15>::value ? 5e-3 : 1e-5;
                    EXPECT_NEAR(read.re, sum.real(), room) << c << " " << f;
                    EXPECT_NEAR(read.im, sum.imag(), room) << c << " " << f;
                }
            }
        }
    }

    // A limit: a table's range may reach where (g a2)^2 is under what its type holds, and there a low-pass
    // reads as not a number at DC; the designer's lowest corners are far above it.
    // @relation(CAT-RESPONSE-023, scope=function)
    TEST(response, AControlWhoseSquareUnderflowsReadsAsNotANumberAtDc) {
        const auto made = catenae::svf_design<float, 1>::from_spec(catenae::svf_spec<float>{});
        ASSERT_TRUE(made.has_value());
        const auto reading = [&made](float lowest) {
            const auto design =
                catenae::svf_controlled_design<float, 1>::from_table(*made, lowest, 0.5f, 0.1f, 1.0f, made->numbers());
            return response_at(design, at_control(lowest), 0.0f);
        };
        EXPECT_TRUE(std::isnan(reading(1e-12f).re));
        for (const float lowest : {1e-8f, 2e-4f}) {
            EXPECT_NEAR(reading(lowest).re, 1.0f, 1e-5f) << lowest;
        }
    }

    /// A state-variable design of one floating row and nothing else.
    catenae::svf_design<float, 1> state_of(const catenae::detail::svf_row<float>& row) {
        return catenae::svf_design<float, 1>::from_table({{row}}, catenae::svf_numbers{}, 0);
    }

    // A limit: a high-pass, a notch, a peak and a morph from its high-pass to its notch are read as the
    // filter they are, no middle term in their numerator, where the filter that runs has what the
    // roundings of a1 and a2 leave it. A notch's own depth is that, and the reading does not show it.
    // The rows are written out, so no maths library moves the figures.
    // @relation(CAT-RESPONSE-022, scope=function)
    TEST(response, ANotchReadsDeeperThanItsWords) {
        struct one_case {
            catenae::detail::svf_row<float> row;
            double                          at;
            double                          level; // as the words have it
            double                          late;
            double                          read_level; // as it is read
            double                          read_late;
        };
        // A notch of Q 28 at 0.00025 of the rate and at 0.002067, each at its centre, and a high-pass of
        // Q 28 at 0.00025 read at a fiftieth of it.
        const std::array<one_case, 3> cases = {{{{0x1.9bc664p-11f, 0x1.24924ap-5f, 1.0f, -0x1.24924ap-5f, 0.0f},
                                                 static_cast<double>(0.00025f),
                                                 -54.017,
                                                 17973765.0,
                                                 -108.539,
                                                 35721.713},
                                                {{0x1.a99344p-8f, 0x1.24924ap-5f, 1.0f, -0x1.24924ap-5f, 0.0f},
                                                 static_cast<double>(0.002067f),
                                                 -86.145,
                                                 87486376.0,
                                                 -123.568,
                                                 4312.2238},
                                                {{0x1.9bc664p-11f, 0x1.24924ap-5f, 1.0f, -0x1.24924ap-5f, -1.0f},
                                                 5e-6,
                                                 -67.955,
                                                 135.68465,
                                                 -67.955,
                                                 22.718463}}};
        for (const one_case& c : cases) {
            const auto            design = state_of(c.row);
            const wide_reading    words  = reading_of(sections_of(design, middle::left_in), static_cast<wide>(c.at));
            const complex<double> read   = response_at(design, c.at);
            const double          late   = group_delay_at(design, c.at);
            EXPECT_NEAR(response_support::decibels(std::abs(words.h)), c.level, 2e-3) << c.at;
            EXPECT_NEAR(static_cast<double>(words.delay) / c.late, 1.0, 1e-3) << c.at;
            EXPECT_NEAR(response_support::decibels(std::hypot(static_cast<wide>(read.re), static_cast<wide>(read.im))),
                        c.read_level, 2e-3)
                << c.at;
            EXPECT_NEAR(late / c.read_late, 1.0, 1e-6) << c.at;
        }
#if !defined(CATENAE_TEST_EMULATED)
        // The stage has the depth of its words: the second notch, a tone at its centre.
        const catenae::svf<float, 1, 1> notch(state_of(cases[1].row));
        const double                    shown = response_support::decibels(
            std::abs(response_support::measured_at<float>(notch, cases[1].at, 1.0, std::size_t{1} << 18U).h));
        std::printf("a float notch of Q 28 at 0.002067: read %.2f dB at its centre, its words %.2f, its stage %.2f\n",
                    cases[1].read_level, cases[1].level, shown);
        EXPECT_NEAR(shown, cases[1].level, 1.0);
#endif
    }

    // And over designs drawn from 0.002 of the rate and Qs to 30: the responses so read are their
    // words with the term left in to 1e-3 dB where they are -20 dB or more, and their delay to a
    // twentieth of itself; in double the two are one to 1e-7. Further down a notch of float words is not
    // near, which the test above shows.
    // @relation(CAT-RESPONSE-022, scope=function)
    TYPED_TEST(response_formats, ANumeratorReadWithNoMiddleTermIsNearItsWords) {
        using sample = TypeParam;
        using real   = typename catenae::svf_spec<sample>::real;
#if defined(CATENAE_TEST_EMULATED)
        const int count = 400;
#else
        const int count = 8000;
#endif
        constexpr std::array<svf_response, 4> kinds = {svf_response::highpass, svf_response::notch, svf_response::peak,
                                                       svf_response::morph};
        numbers                               draw(31);
        errors                                high; // at -20 dB and more
        int                                   made = 0;
        int                                   bare = 0;
        for (int i = 0; i < count; ++i) {
            const double corner = 0.002 * std::pow(225.0, draw.next());
            const double q      = 0.3 * std::pow(100.0, draw.next());
            const auto   design = catenae::svf_design<sample, 1>::from_spec(
                catenae::svf_spec<sample>{}
                    .with_response(kinds[static_cast<std::size_t>(i % 4)])
                    .with_frequency(static_cast<real>(corner))
                    .with_q(static_cast<real>(q))
                    .with_position(static_cast<real>(0.5 + 0.25 * draw.next())));
            if (!design.has_value()) {
                continue;
            }
            ++made;
            bare += response_support::is_bare(design->rows()[0]) ? 1 : 0;
            const auto words = sections_of(*design, middle::left_in);
            for (int j = 0; j < 8; ++j) {
                const double f =
                    j % 2 == 0 ? corner * (1.0 + (draw.next() - 0.5) / q) : 0.5 * std::pow(1e-4, draw.next());
                const wide_reading want = reading_of(words, static_cast<wide>(f));
                if (f < 0.5 && std::abs(want.h) >= 0.1L) {
                    high.take(response_at(*design, f), group_delay_at(*design, f), want, 1);
                }
            }
        }
        std::printf(
            "%d of %d of no middle term against their words with it, from -20 dB: %.3Lg dB and a delay %.3Lg of "
            "itself\n",
            bare, made, high.level, high.of_own);
        EXPECT_EQ(bare, made);
        EXPECT_GT(made, count / 2);
        EXPECT_LT(high.level, (std::is_same<sample, double>::value ? 1e-7L : 1e-3L));
        EXPECT_LT(high.of_own, (std::is_same<sample, double>::value ? 1e-7L : 0.05L));
    }

} // namespace
