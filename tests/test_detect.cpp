/// @file test_detect.cpp
/// @brief What a dynamics stage takes its level of (include/catenae/detect.h): the default form is
/// the stage it was, a filter that changes nothing is no filter, a filter's output is what is
/// detected, and the limits the cards state, the de-esser among them.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <memory>
#include <random>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/agc.h"
#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/compressor.h"
#include "catenae/delay.h"
#include "catenae/detect.h"
#include "catenae/expander.h"
#include "catenae/gain.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "dynamics_tables.h"

namespace {

    using catenae::compressor;
    using catenae::compressor_design;
    using catenae::compressor_spec;
    using catenae::expander;
    using catenae::expander_design;
    using catenae::expander_spec;
    namespace detect = catenae::detect;

    constexpr double k_pi   = 3.14159265358979323846;
    constexpr double k_rate = 48000.0;

    template <typename S>
    using raw = catenae::storage_t<S>;

    /// A filter that changes nothing, in place.
    template <typename S, std::size_t Ch>
    struct pass : catenae::one_to_one_immediate {
        using input_port                    = catenae::port<S, Ch>;
        using output_port                   = catenae::port<S, Ch>;
        static constexpr bool is_in_place   = true;
        static constexpr bool rests_at_zero = true;
        struct state {};
        using workspace = catenae::no_workspace;

        std::size_t run(state&, workspace&, catenae::span<const raw<S>> in, catenae::span<raw<S>> out) const noexcept {
            std::copy(in.begin(), in.end(), out.begin());
            return in.size() / Ch;
        }
    };

    /// A filter that exchanges a frame's first and last channels, not in place: it changes no
    /// frame's largest magnitude.
    template <typename S, std::size_t Ch>
    struct exchange : catenae::one_to_one_immediate {
        using input_port                    = catenae::port<S, Ch>;
        using output_port                   = catenae::port<S, Ch>;
        static constexpr bool is_in_place   = false;
        static constexpr bool rests_at_zero = true;
        struct state {};
        using workspace = catenae::no_workspace;

        std::size_t run(state&, workspace&, catenae::span<const raw<S>> in, catenae::span<raw<S>> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t f = 0; f < frames; ++f) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    out[f * Ch + c] = in[f * Ch + (Ch - 1 - c)];
                }
            }
            return frames;
        }
    };

    /// A filter that holds a view, as a long FIR's design does.
    struct viewing : pass<float, 2> {};

} // namespace


template <>
struct catenae::is_stage<pass<float, 2>> : std::true_type {};
template <>
struct catenae::is_stage<pass<double, 2>> : std::true_type {};
template <>
struct catenae::is_stage<pass<catenae::q4_27, 2>> : std::true_type {};
template <>
struct catenae::is_stage<pass<catenae::q4_27, 1>> : std::true_type {};
template <>
struct catenae::is_stage<exchange<float, 2>> : std::true_type {};
template <>
struct catenae::is_stage<exchange<double, 2>> : std::true_type {};
template <>
struct catenae::is_stage<exchange<catenae::q4_27, 2>> : std::true_type {};
template <>
struct catenae::is_stage<viewing> : std::true_type {};
template <>
struct catenae::holds_view<viewing> : std::true_type {};


namespace {

    /// What a filter runs over: the sample where it floats, Q4.27 in fixed point.
    template <typename S>
    using detected_t = std::conditional_t<catenae::format_traits<S>::is_fixed_point, catenae::q4_27, S>;

    /// v (full scale 1) in S, rounded and saturated.
    template <typename S>
    raw<S> in_format(double v) {
        if constexpr (catenae::format_traits<S>::is_fixed_point) {
            const double scale = std::ldexp(1.0, catenae::format_traits<S>::fraction_bits);
            const double lo    = static_cast<double>(std::numeric_limits<raw<S>>::min());
            const double hi    = static_cast<double>(std::numeric_limits<raw<S>>::max());
            return static_cast<raw<S>>(std::min(hi, std::max(lo, std::round(v * scale))));
        }
        else {
            return static_cast<raw<S>>(v);
        }
    }

    /// x in full scales.
    template <typename S>
    double in_full_scales(raw<S> x) {
        if constexpr (catenae::format_traits<S>::is_fixed_point) {
            return std::ldexp(static_cast<double>(x), -catenae::format_traits<S>::fraction_bits);
        }
        else {
            return static_cast<double>(x);
        }
    }

    /// A stereo programme: bursts of noise at falling and rising levels, the channels unlike, with
    /// the format's most negative word and its largest among them.
    template <typename S>
    std::vector<raw<S>> programme(std::size_t frames, std::uint32_t seed) {
        std::mt19937                           gen(seed);
        std::uniform_real_distribution<double> u(-1.0, 1.0);
        const double                           levels[] = {-6.0, -40.0, -18.0, -70.0, -3.0, -30.0, -110.0, -12.0};
        std::vector<raw<S>>                    x(frames * 2);
        for (std::size_t f = 0; f < frames; ++f) {
            const double a = std::pow(10.0, levels[(f / 700) % 8] / 20.0);
            x[2 * f]       = in_format<S>(a * u(gen));
            x[2 * f + 1]   = in_format<S>(0.5 * a * u(gen));
        }
        x[2 * 333]     = std::numeric_limits<raw<S>>::lowest();
        x[2 * 334 + 1] = std::numeric_limits<raw<S>>::max();
        return x;
    }

    /// `stage` from reset over `x`, `Ch` channels, in calls of the sizes `seed` draws, in place or not.
    template <typename Stage, typename V>
    std::vector<V> run_over(const Stage& stage, const std::vector<V>& x, std::size_t ch, std::uint32_t seed,
                            bool in_place = false) {
        using traits = catenae::stage_traits<Stage>;
        auto st      = std::make_unique<typename traits::state>();
        auto ws      = std::make_unique<typename traits::workspace>();
        traits::reset(stage, *st);
        std::vector<V> y  = in_place ? x : std::vector<V>(x.size(), V{});
        std::size_t    at = 0;
        for (const std::size_t n : catenae_test::splits(x.size() / ch, 211, seed)) {
            const V* from = (in_place ? y.data() : x.data()) + at * ch;
            static_cast<void>(stage.run(*st, *ws, catenae::span<const V>(from, n * ch),
                                        catenae::span<V>(y.data() + at * ch, n * ch)));
            at += n;
        }
        return y;
    }

    /// The reductions a stage's detector holds after each frame, from reset, a frame a call.
    template <typename Stage, typename V>
    std::vector<double> reductions(const Stage& stage, const std::vector<V>& x, std::size_t ch) {
        using traits = catenae::stage_traits<Stage>;
        auto st      = std::make_unique<typename traits::state>();
        auto ws      = std::make_unique<typename traits::workspace>();
        traits::reset(stage, *st);
        std::vector<V>      y(ch);
        std::vector<double> r;
        for (std::size_t f = 0; f < x.size() / ch; ++f) {
            static_cast<void>(
                stage.run(*st, *ws, catenae::span<const V>(x.data() + f * ch, ch), catenae::span<V>(y.data(), ch)));
            r.push_back(static_cast<double>(st->reduced));
        }
        return r;
    }

    compressor_spec deesser_spec() {
        return compressor_spec{-30.0, 4.0, 6.0, 48.0, 2400.0, 0.0};
    }

    expander_spec gate_spec() {
        return expander_spec{-45.0, 3.0, 6.0, 40.0, 24.0, 480u, 2400.0};
    }

    template <typename T>
    class detect_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double, catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(detect_formats, formats, );

    template <typename T>
    class detect_exact_formats : public ::testing::Test {};

    /// The formats whose detected signal is their own: a filter that changes nothing is no filter.
    using exact_formats = ::testing::Types<float, double, catenae::q15, catenae::q4_27>;
    TYPED_TEST_SUITE(detect_exact_formats, exact_formats, );

    // @relation(CAT-DETECT-001, CAT-DETECT-002, CAT-DETECT-005, scope=function)
    TYPED_TEST(detect_formats, TheDefaultFormIsTheStageItWas) {
        using sample = TypeParam;
        static_assert(std::is_same<compressor<sample, 2>, compressor<sample, 2, detect::input<>, 64>>::value,
                      "the default");
        static_assert(std::is_same<expander<sample, 2>, expander<sample, 2, detect::input<>, 64>>::value,
                      "the default");
        using level = typename compressor_design<sample>::value_type;
        static_assert(sizeof(typename catenae::stage_traits<compressor<sample, 2>>::state) == 2 * sizeof(level),
                      "the detector's two values, nothing more");
        static_assert(std::is_same<typename catenae::stage_traits<compressor<sample, 2>>::workspace,
                                   catenae::no_workspace>::value,
                      "no workspace");
        static_assert(catenae::stage_traits<compressor<sample, 2>>::rests_at_zero, "at rest at zero");
        static_assert(
            std::is_same<typename catenae::stage_traits<expander<sample, 2>>::workspace, catenae::no_workspace>::value,
            "no workspace");
        static_assert(sizeof(compressor<sample, 2>) == sizeof(compressor_design<sample>), "the design alone");
        static_assert(sizeof(expander<sample, 2>) == sizeof(expander_design<sample>), "the design alone");
        using passing = pass<detected_t<sample>, 2>;
        static_assert(!catenae::stage_traits<compressor<sample, 2, detect::input<passing>>>::rests_at_zero,
                      "a filtered stage resets its filter");
        static_assert(catenae::stage_traits<compressor<sample, 2, detect::input<passing>>>::has_exact_latency
                          && catenae::stage_traits<compressor<sample, 2, detect::input<passing>>>::exact_latency
                                 == catenae::ratio{0, 1},
                      "a filtered stage's latency is 0");
        static_assert(catenae::stage_traits<expander<sample, 2, detect::input<passing>>>::exact_latency
                          == catenae::ratio{0, 1},
                      "a filtered stage's latency is 0");
    }

    // @relation(CAT-DETECT-002, CAT-DETECT-003, CAT-COMPRESSOR-008, CAT-EXPANDER-009, scope=function)
    TYPED_TEST(detect_exact_formats, AFilterThatChangesNothingIsNoFilter) {
        using sample  = TypeParam;
        const auto cd = *compressor_design<sample>::from_spec(deesser_spec().with_makeup_db(2.0));
        const auto ed = *expander_design<sample>::from_spec(gate_spec());
        const auto x  = programme<sample>(6000, 5);
        const auto cu = run_over(compressor<sample, 2>(cd), x, 2, 1);
        const auto eu = run_over(expander<sample, 2>(ed), x, 2, 1);
        using passing = pass<detected_t<sample>, 2>;
        for (const bool in_place : {false, true}) {
            for (std::uint32_t seed = 2; seed < 5; ++seed) {
                EXPECT_TRUE(catenae_test::bit_equal(
                    run_over(compressor<sample, 2, detect::input<passing>>(cd, passing{}), x, 2, seed, in_place), cu));
                EXPECT_TRUE(catenae_test::bit_equal(
                    run_over(compressor<sample, 2, detect::input<passing>, 1>(cd, passing{}), x, 2, seed, in_place),
                    cu));
                EXPECT_TRUE(catenae_test::bit_equal(
                    run_over(compressor<sample, 2, detect::input<passing>, 7>(cd, passing{}), x, 2, seed, in_place),
                    cu));
                EXPECT_TRUE(catenae_test::bit_equal(
                    run_over(expander<sample, 2, detect::input<passing>>(ed, passing{}), x, 2, seed, in_place), eu));
                EXPECT_TRUE(catenae_test::bit_equal(
                    run_over(expander<sample, 2, detect::input<passing>, 7>(ed, passing{}), x, 2, seed, in_place), eu));
                if constexpr (!catenae::format_traits<sample>::is_fixed_point
                              || std::is_same<sample, catenae::q4_27>::value) {
                    // Not in place: the filter reads the input and writes the workspace.
                    using exchanging = exchange<sample, 2>;
                    EXPECT_TRUE(catenae_test::bit_equal(
                        run_over(compressor<sample, 2, detect::input<exchanging>, 5>(cd, exchanging{}), x, 2, seed,
                                 in_place),
                        cu));
                    EXPECT_TRUE(catenae_test::bit_equal(
                        run_over(expander<sample, 2, detect::input<exchanging>>(ed, exchanging{}), x, 2, seed,
                                 in_place),
                        eu));
                }
            }
        }
    }

    // @relation(CAT-DETECT-002, CAT-DETECT-003, CAT-COMPRESSOR-008, CAT-EXPANDER-009, scope=function)
    TYPED_TEST(detect_formats, TheHarnessHolds) {
        using sample   = TypeParam;
        using detected = detected_t<sample>;
        using bq       = catenae::biquad<detected, 2>;
        const bq   hp(*catenae::biquad_design<detected>::from_spec(
            catenae::biquad_spec{catenae::biquad_response::highpass, 5000.0 / k_rate, 0.7071, 0.0}));
        const auto c = compressor<sample, 2, detect::input<bq>>::from_spec(deesser_spec(), hp);
        const auto e = expander<sample, 2, detect::input<bq>, 9>::from_spec(gate_spec(), hp);
        ASSERT_TRUE(c.has_value() && e.has_value());
        EXPECT_TRUE(catenae_test::reset_ignores_storage(*c));
        EXPECT_TRUE(catenae_test::counts_are_exact(*c));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(*c, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(*c));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(*e));
        EXPECT_TRUE(catenae_test::counts_are_exact(*e));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(*e, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(*e));
        // Silence in is silence out, whatever the filter holds.
        const auto x = programme<sample>(1000, 3);
        auto       y = x;
        y.resize(x.size() + 4000, raw<sample>{0});
        const auto out = run_over(*c, y, 2, 4);
        for (std::size_t i = x.size(); i < out.size(); ++i) {
            ASSERT_EQ(out[i], raw<sample>{0}) << i;
        }
    }

    // @relation(CAT-DETECT-005, scope=function)
    TYPED_TEST(detect_formats, TheFilterIsHeldAndReached) {
        using sample      = TypeParam;
        using detected    = detected_t<sample>;
        using bq          = catenae::biquad<detected, 2>;
        const auto design = *catenae::biquad_design<detected>::from_spec(
            catenae::biquad_spec{catenae::biquad_response::highpass, 5000.0 / k_rate, 0.7071, 0.0});
        const auto other = *catenae::biquad_design<detected>::from_spec(
            catenae::biquad_spec{catenae::biquad_response::highpass, 2000.0 / k_rate, 0.7071, 0.0});
        const auto cd             = *compressor_design<sample>::from_spec(deesser_spec());
        using filtered_compressor = compressor<sample, 2, detect::input<bq>>;
        filtered_compressor made_by_hand(cd, bq(design));
        const auto          made = filtered_compressor::from_spec(deesser_spec(), bq(design));
        ASSERT_TRUE(made.has_value());
        const auto x = programme<sample>(3000, 8);
        EXPECT_TRUE(catenae_test::bit_equal(run_over(*made, x, 2, 1), run_over(made_by_hand, x, 2, 1)));
        // The filter is the one given, and is changed in place.
        made_by_hand.filter().set_design(other);
        EXPECT_TRUE(catenae_test::bit_equal(run_over(made_by_hand, x, 2, 1),
                                            run_over(filtered_compressor(cd, bq(other)), x, 2, 1)));
        EXPECT_FALSE(catenae_test::bit_equal(run_over(made_by_hand, x, 2, 1), run_over(*made, x, 2, 1)));
        const filtered_compressor& held = made_by_hand;
        static_assert(std::is_same<decltype(held.filter()), const bq&>::value, "const access");
        using filtered_expander = expander<sample, 2, detect::input<bq>>;
        filtered_expander ex(*expander_design<sample>::from_spec(gate_spec()), bq(design));
        ex.filter().set_design(other);
        EXPECT_TRUE(catenae_test::bit_equal(run_over(ex, x, 2, 1),
                                            run_over(filtered_expander(ex.design(), bq(other)), x, 2, 1)));
    }

    // @relation(CAT-DETECT-006, scope=function)
    TEST(detect, WhatTheStagePublishesFollowsTheFilter) {
        static_assert(!catenae::holds_view<compressor<float, 2>>::value, "no view");
        static_assert(!catenae::is_chain<compressor<float, 2>>::value, "not a chain");
        static_assert(catenae::holds_view<compressor<float, 2, detect::input<viewing>>>::value, "the filter's view");
        static_assert(catenae::holds_view<expander<float, 2, detect::input<viewing>>>::value, "the filter's view");
        static_assert(!catenae::is_chain<compressor<float, 2, detect::input<viewing>>>::value, "not a chain");
        const auto two = catenae::chain(catenae::gain<float, 2>(1.0f, 0u));
        using held     = std::remove_const_t<decltype(two)>;
        static_assert(catenae::is_chain<compressor<float, 2, detect::input<held>>>::value, "around a chain");
        static_assert(catenae::is_chain<expander<float, 2, detect::input<held>>>::value, "around a chain");
        static_assert(!catenae::holds_view<compressor<float, 2, detect::input<held>>>::value, "no view");
        // A chain is a filter: its frames arrive in the call.
        const compressor<float, 2, detect::input<held>> c(*compressor_design<float>::from_spec(deesser_spec()), two);
        const auto                                      x = programme<float>(2000, 4);
        EXPECT_TRUE(catenae_test::bit_equal(
            run_over(c, x, 2, 1),
            run_over(compressor<float, 2>(*compressor_design<float>::from_spec(deesser_spec())), x, 2, 1)));
    }

    /// Speech, the design's 4.4: a vowel for a quarter of a second (a 180 Hz sawtooth's first
    /// twelve harmonics, each 1/h, scaled by 1/8), then a sibilant (white noise of deviation 0.08
    /// through a band-pass at 7 kHz, Q 2), a frame at a time.
    class speech_source {
      public:
        explicit speech_source(unsigned seed)
        : m_gen(seed)
        , m_band(*catenae::biquad_design<double>::from_spec(
              catenae::biquad_spec{catenae::biquad_response::bandpass_peak, 7000.0 / k_rate, 2.0, 0.0})) {
            catenae::stage_traits<catenae::biquad<double, 1>>::reset(m_band, m_state);
        }

        /// The next frame's value.
        double next() {
            const std::size_t f = m_frame++;
            double            s = 0.0;
            if ((f / 12000) % 2 == 0) {
                for (int h = 1; h <= 12; ++h) {
                    s += std::sin(2.0 * k_pi * 180.0 * h * static_cast<double>(f) / k_rate) / h;
                }
                s *= 0.125;
            }
            double                w = 0.08 * m_noise(m_gen);
            double                b = 0.0;
            catenae::no_workspace nw{};
            static_cast<void>(
                m_band.run(m_state, nw, catenae::span<const double>(&w, 1), catenae::span<double>(&b, 1)));
            return (f / 12000) % 2 != 0 ? b : s;
        }

      private:
        std::mt19937                                             m_gen;
        std::normal_distribution<double>                         m_noise{0.0, 1.0};
        catenae::biquad<double, 1>                               m_band;
        catenae::stage_traits<catenae::biquad<double, 1>>::state m_state{};
        std::size_t                                              m_frame = 0;
    };

    /// Stereo speech, the same on both channels, in a format's words.
    template <typename S>
    std::vector<raw<S>> speech_in(std::size_t frames, unsigned seed) {
        speech_source       source(seed);
        std::vector<raw<S>> x(frames * 2);
        for (std::size_t f = 0; f < frames; ++f) {
            x[2 * f] = x[2 * f + 1] = in_format<S>(source.next());
        }
        return x;
    }

    /// The reduction of y against x over frames [a, b), in dB, each word read in full scales.
    template <typename S>
    double reduction_db(const std::vector<raw<S>>& y, const std::vector<raw<S>>& x, std::size_t a, std::size_t b) {
        double px = 0.0;
        double py = 0.0;
        for (std::size_t i = 2 * a; i < 2 * b; ++i) {
            const double xi = in_full_scales<S>(x[i]);
            const double yi = in_full_scales<S>(y[i]);
            px += xi * xi;
            py += yi * yi;
        }
        return 10.0 * std::log10(px / py);
    }

    template <typename T>
    class deesser_formats : public ::testing::Test {};

    using deesser_types = ::testing::Types<float, double, catenae::q15, catenae::q31>;
    TYPED_TEST_SUITE(deesser_formats, deesser_types, );

    // @relation(CAT-COMPRESSOR-009, scope=function)
    TYPED_TEST(deesser_formats, AHighPassInTheDetectorMakesADeEsser) {
        using sample   = TypeParam;
        using detected = detected_t<sample>;
        // A quarter of a second of vowel to settle, then a sibilant and a vowel, each measured; an
        // output is measured before the next is made, so that a board's heap holds two at most.
        constexpr std::size_t frames   = 3 * 12000;
        constexpr std::size_t sibilant = 12000;
        constexpr std::size_t vowel    = 24000;
        const auto            cd       = *compressor_design<sample>::from_spec(deesser_spec());
        using bq                       = catenae::biquad<detected, 2>;
        const bq hp(*catenae::biquad_design<detected>::from_spec(
            catenae::biquad_spec{catenae::biquad_response::highpass, 5000.0 / k_rate, 0.7071, 0.0}));
        for (const unsigned seed : {7u, 11u}) {
            const auto x              = speech_in<sample>(frames, seed);
            double     vowel_plain    = 0.0;
            double     sibilant_plain = 0.0;
            {
                const auto plain = run_over(compressor<sample, 2>(cd), x, 2, seed);
                vowel_plain      = reduction_db<sample>(plain, x, vowel, vowel + 12000);
                sibilant_plain   = reduction_db<sample>(plain, x, sibilant, sibilant + 12000);
            }
            const auto   filtered       = run_over(compressor<sample, 2, detect::input<bq>>(cd, hp), x, 2, seed);
            const double vowel_deessed  = reduction_db<sample>(filtered, x, vowel, vowel + 12000);
            const double sibilant_deess = reduction_db<sample>(filtered, x, sibilant, sibilant + 12000);
            std::printf("[ measured ] de-esser, seed %u: its input detected, the vowel %.2f dB and the sibilant "
                        "%.2f dB; through the high-pass, %.2f and %.2f\n",
                        seed, vowel_plain, sibilant_plain, vowel_deessed, sibilant_deess);
            // Detecting its input it cuts the vowel most; detecting the high-passed copy it leaves the
            // vowel almost alone and cuts the sibilant by its own level.
            EXPECT_GT(vowel_plain, 11.5);
            EXPECT_GT(sibilant_plain, 7.0);
            EXPECT_LT(vowel_deessed, 1.5);
            EXPECT_GT(sibilant_deess, 6.0);
            EXPECT_LT(sibilant_deess, sibilant_plain);
        }
    }

    // @relation(CAT-DETECT-002, CAT-COMPRESSOR-010, CAT-EXPANDER-010, scope=function)
    TEST(detect, AFiltersLatencyDelaysTheDetection) {
        // A filter that delays by 16 frames: the filtered stage's detector over x is the plain
        // stage's over x delayed by 16, frame for frame, and the audio is not delayed.
        constexpr std::size_t lag = 16;
        using delayed             = catenae::delay<float, 2, lag>;
        const auto         x      = programme<float>(5000, 6);
        std::vector<float> late(x.size(), 0.0f);
        std::copy(x.begin(), x.end() - 2 * lag, late.begin() + 2 * lag);
        const auto cd = *compressor_design<float>::from_spec(deesser_spec());
        const auto ed = *expander_design<float>::from_spec(gate_spec());
        EXPECT_EQ(reductions(compressor<float, 2, detect::input<delayed>>(cd, delayed{}), x, 2),
                  reductions(compressor<float, 2>(cd), late, 2));
        EXPECT_EQ(reductions(expander<float, 2, detect::input<delayed>>(ed, delayed{}), x, 2),
                  reductions(expander<float, 2>(ed), late, 2));
        static_assert(catenae::stage_traits<compressor<float, 2, detect::input<delayed>>>::exact_latency
                          == catenae::ratio{0, 1},
                      "the stage's latency is 0");
    }

    /// Bits in Q7.24 to dB.
    constexpr double k_db_per_q7_24 = 6.0205999132796239042747778944899 / 16777216.0;

    // @relation(CAT-COMPRESSOR-011, CAT-EXPANDER-011, scope=function)
    TEST(detect, Q31sCopyMovesTheLevelWithinItsBound) {
        // Every sample in the octave below each level, both signs: the level of q31's Q4.27 copy
        // against the level of its own bits, the stages' two paths.
        struct row {
            int    level;
            double bound;
        };
#if defined(CATENAE_TEST_EMULATED)
        constexpr std::uint32_t stride = 97;
#else
        constexpr std::uint32_t stride = 1;
#endif
        for (const row r : {row{-60, 0.0001}, row{-100, 0.0066}}) {
            const auto hi    = static_cast<std::uint32_t>(std::ldexp(1.0, 31) * std::pow(10.0, r.level / 20.0));
            double     worst = 0.0;
            for (std::uint32_t a = hi / 2; a <= hi; a += stride) {
                for (const std::int32_t x : {static_cast<std::int32_t>(a), -static_cast<std::int32_t>(a)}) {
                    const std::int32_t own  = catenae::detail::frame_level_fixed<std::int32_t, 1, 31>(&x);
                    const std::int32_t copy = catenae::detail::detect_copy<catenae::q31>(x);
                    const std::int32_t from = catenae::detail::frame_level_fixed<std::int32_t, 1, 27>(&copy);
                    worst = std::max(worst, std::fabs(static_cast<double>(own - from)) * k_db_per_q7_24);
                }
            }
            std::printf("[ measured ] q31's copy at %d dBFS: the level within %.4f dB of its own bits'\n", r.level,
                        worst);
            EXPECT_LE(worst, r.bound) << r.level;
        }
        // The copy is convert's bits.
        for (const std::int32_t x : {0, 7, 8, -8, -9, 1000003, -1000003, 2147483647, -2147483647 - 1}) {
            EXPECT_EQ(catenae::detail::detect_copy<catenae::q31>(x),
                      (catenae::detail::converter<catenae::q31, catenae::q4_27>{}(x)));
        }
        // Through the stage: a filter that changes nothing moves q31's output, and the detector
        // stays within the bound's reduction wherever the level is at or above -100 dBFS.
        const auto cd = *compressor_design<catenae::q31>::from_spec(deesser_spec());
        using passing = pass<catenae::q4_27, 2>;
        std::vector<std::int32_t> x(2 * 4800);
        for (std::size_t f = 0; f < 4800; ++f) {
            const double level = -20.0 - 80.0 * static_cast<double>(f) / 4800.0;
            x[2 * f]           = x[2 * f + 1] =
                in_format<catenae::q31>(std::pow(10.0, level / 20.0) * std::sin(0.05 * static_cast<double>(f)));
        }
        const auto plain    = reductions(compressor<catenae::q31, 2>(cd), x, 2);
        const auto filtered = reductions(compressor<catenae::q31, 2, detect::input<passing>>(cd, passing{}), x, 2);
        double     worst    = 0.0;
        for (std::size_t f = 0; f < plain.size(); ++f) {
            worst = std::max(worst, std::fabs(plain[f] - filtered[f]) * k_db_per_q7_24);
        }
        std::printf("[ measured ] q31 through a filter that changes nothing: the reduction within %.5f dB\n", worst);
        EXPECT_LE(worst, 0.0066);
    }

    // @relation(CAT-COMPRESSOR-012, CAT-EXPANDER-012, scope=function)
    TEST(detect, Q427HasNoHeadroomForAFilterAboveFullScale) {
        // 8.0 (+18 dBFS) through a boost of 12 dB: Q4.27's copy is held at its rail of 16 and reads
        // 5.98 dB less than float's 31.85, so the compressor reduces less.
        const auto            spec   = compressor_spec{-30.0, 4.0, 6.0, 48.0, 4800.0, 0.0};
        const double          boost  = std::pow(10.0, 12.0 / 20.0);
        constexpr std::size_t frames = 4800;
        using gain_float             = catenae::gain<float, 2>;
        using gain_fixed             = catenae::gain<catenae::q4_27, 2>;
        const std::vector<float>        xf(2 * frames, 8.0f);
        const std::vector<std::int32_t> xq(2 * frames, std::int32_t{8} << 27);
        const auto                      yf =
            run_over(compressor<float, 2, detect::input<gain_float>>(*compressor_design<float>::from_spec(spec),
                                                                     gain_float(static_cast<float>(boost), 0u)),
                     xf, 2, 1);
        const auto   yq        = run_over(compressor<catenae::q4_27, 2, detect::input<gain_fixed>>(
                                     *compressor_design<catenae::q4_27>::from_spec(spec),
                                     gain_fixed(static_cast<std::int32_t>(boost * 134217728.0), 0u)),
                                          xq, 2, 1);
        const double cut_float = -20.0 * std::log10(static_cast<double>(yf.back()) / 8.0);
        const double cut_fixed = -20.0 * std::log10(static_cast<double>(yq.back()) / static_cast<double>(xq.back()));
        std::printf("[ measured ] +18 dBFS through +12 dB: float reduces by %.2f dB, Q4.27 by %.2f dB\n", cut_float,
                    cut_fixed);
        const double low = 20.0 * std::log10(8.0 * boost / 16.0);
        EXPECT_NEAR(cut_float - cut_fixed, (1.0 - 1.0 / 4.0) * low, 0.05);
        // The expander reads its level low the same way, and so expands where float would not.
        const auto   es         = expander_spec{40.0, 2.0, 0.0, 40.0, 0.0, 0u, 0.0};
        const auto   zf         = run_over(expander<float, 2, detect::input<gain_float>>(
                                     *expander_design<float>::from_spec(es), gain_float(static_cast<float>(boost), 0u)),
                                           xf, 2, 1);
        const auto   zq         = run_over(expander<catenae::q4_27, 2, detect::input<gain_fixed>>(
                                     *expander_design<catenae::q4_27>::from_spec(es),
                                     gain_fixed(static_cast<std::int32_t>(boost * 134217728.0), 0u)),
                                           xq, 2, 1);
        const double ecut_float = -20.0 * std::log10(static_cast<double>(zf.back()) / 8.0);
        const double ecut_fixed = -20.0 * std::log10(static_cast<double>(zq.back()) / static_cast<double>(xq.back()));
        std::printf("[ measured ] the expander at +40 dB: float cuts %.2f dB, Q4.27 %.2f dB\n", ecut_float, ecut_fixed);
        EXPECT_NEAR(ecut_fixed - ecut_float, (2.0 - 1.0) * low, 0.05);
    }

    /// Whether b is within `ulps` float ulps of a.
    bool within_ulps(float a, float b, int ulps) {
        float lo = a;
        float hi = a;
        for (int i = 0; i < ulps; ++i) {
            lo = std::nextafter(lo, -std::numeric_limits<float>::infinity());
            hi = std::nextafter(hi, std::numeric_limits<float>::infinity());
        }
        return b >= lo && b <= hi;
    }

    // @relation(CAT-COMPRESSOR-009, scope=function)
    TEST(detect, TheDeEssersTablesAreWhatFromSpecGives) {
        // examples/dynamics_tables.h's de-esser: from from_spec() on the hosted Linux leg, bit for bit;
        // within a float ulp, or one of a fixed coefficient's LSBs, wherever another libm rounds the
        // double design otherwise, and its tails within a frame.
        const compressor_spec      spec{-30.0, 4.0, 6.0, 48.0, 4800.0, 3.0};
        const catenae::biquad_spec hp{catenae::biquad_response::highpass, 5000.0 / k_rate, 0.7071, 0.0};
        const auto                 c   = compressor_design<float>::from_spec(spec);
        const auto                 c31 = compressor_design<catenae::q31>::from_spec(spec);
        const auto                 f   = catenae::biquad_design<float>::from_spec(hp);
        const auto                 q   = catenae::biquad_design<catenae::q4_27>::from_spec(hp);
        ASSERT_TRUE(c.has_value() && c31.has_value() && f.has_value() && q.has_value());
        const auto& ct = example::deesser_design.numbers();
        const auto& cm = c->numbers();
        for (const auto& [table, made] : {std::pair<float, float>{ct.threshold, cm.threshold},
                                          {ct.half_knee, cm.half_knee},
                                          {ct.above, cm.above},
                                          {ct.knee_scale, cm.knee_scale},
                                          {ct.makeup, cm.makeup},
                                          {ct.attack, cm.attack},
                                          {ct.attack_complement, cm.attack_complement},
                                          {ct.release, cm.release},
                                          {ct.release_complement, cm.release_complement}}) {
            EXPECT_TRUE(within_ulps(made, table, 1)) << table << " " << made;
        }
        const auto& qt = example::deesser_design_q31.numbers();
        const auto& qm = c31->numbers();
        EXPECT_TRUE(qt.threshold == qm.threshold && qt.half_knee == qm.half_knee && qt.above == qm.above
                    && qt.knee_inverse == qm.knee_inverse && qt.knee_shift == qm.knee_shift && qt.makeup == qm.makeup);
        EXPECT_LE(std::abs(qt.attack - qm.attack), 1);
        EXPECT_LE(std::abs(qt.release - qm.release), 1);
        for (std::size_t i = 0; i < 5; ++i) {
            EXPECT_TRUE(within_ulps(f->table()[0][i], example::deesser_highpass.table()[0][i], 1)) << i;
            EXPECT_LE(std::abs(q->table()[0][i] - example::deesser_highpass_q4_27.table()[0][i]), 1) << i;
        }
        EXPECT_EQ(q->gain_shift(), example::deesser_highpass_q4_27.gain_shift());
        for (const auto& [table, made] : {std::pair<catenae::biquad_numbers, catenae::biquad_numbers>{
                                              example::deesser_highpass.numbers(), f->numbers()},
                                          {example::deesser_highpass_q4_27.numbers(), q->numbers()}}) {
            EXPECT_TRUE(within_ulps(made.nominal_latency, table.nominal_latency, 1));
            EXPECT_TRUE(within_ulps(made.latency_deviation, table.latency_deviation, 1));
            EXPECT_LE(std::max(made.tail_frames, table.tail_frames) - std::min(made.tail_frames, table.tail_frames),
                      std::size_t{1});
            EXPECT_LE(std::max(made.practical_tail_frames, table.practical_tail_frames)
                          - std::min(made.practical_tail_frames, table.practical_tail_frames),
                      std::size_t{1});
            EXPECT_EQ(made.flush_residue, table.flush_residue);
        }
        // The example's chains are the stages from_spec() makes, bit for bit over the speech.
        const auto xf    = speech_in<float>(24000, 7);
        const auto plain = example::deesser.stage<0>();
        EXPECT_TRUE(catenae_test::bit_equal(
            run_over(plain, xf, 2, 3),
            run_over(example::deesser_t::from_spec(spec, catenae::biquad<float, 2>(example::deesser_highpass)).value(),
                     xf, 2, 3)));
    }

    template <typename T>
    class detect_agc_formats : public ::testing::Test {};

    TYPED_TEST_SUITE(detect_agc_formats, formats, );

    // @relation(CAT-AGC-067, scope=function)
    TYPED_TEST(detect_agc_formats, TheDetectFormIsASecondSpellingOfTheWeighting) {
        using sample   = TypeParam;
        using detected = detected_t<sample>;
        using bq       = catenae::biquad<detected, 2>;
        static_assert(!std::is_same<catenae::agc<sample, 2, bq>, catenae::agc<sample, 2, detect::input<bq>>>::value,
                      "a type of its own");
        static_assert(!std::is_same<catenae::agc<sample, 2>, catenae::agc<sample, 2, detect::input<>>>::value,
                      "a type of its own");
        static_assert(std::is_same<typename catenae::agc<sample, 2, detect::input<bq>>::weighting_type, bq>::value,
                      "its weighting");
        static_assert(sizeof(catenae::agc<sample, 2, bq>) == sizeof(catenae::agc<sample, 2, detect::input<bq>>),
                      "the same");
        static_assert(sizeof(typename catenae::stage_traits<catenae::agc<sample, 2, bq>>::state)
                          == sizeof(typename catenae::stage_traits<catenae::agc<sample, 2, detect::input<bq>>>::state),
                      "the same state");
        const bq   hp(*catenae::biquad_design<detected>::from_spec(
            catenae::biquad_spec{catenae::biquad_response::highpass, 200.0 / k_rate, 0.7071, 0.0}));
        const auto spec = catenae::agc_spec{}.with_gate_frames(480.0).with_integration_frames(2400.0);
        const auto a    = catenae::agc<sample, 2, bq>::from_spec(spec, hp);
        const auto b    = catenae::agc<sample, 2, detect::input<bq>>::from_spec(spec, hp);
        const auto c    = catenae::agc<sample, 2>::from_spec(spec);
        const auto d    = catenae::agc<sample, 2, detect::input<>>::from_spec(spec);
        ASSERT_TRUE(a.has_value() && b.has_value() && c.has_value() && d.has_value());
        const auto x = programme<sample>(20000, 9);
        EXPECT_TRUE(catenae_test::bit_equal(run_over(*a, x, 2, 1), run_over(*b, x, 2, 1)));
        EXPECT_TRUE(catenae_test::bit_equal(run_over(*c, x, 2, 1), run_over(*d, x, 2, 1)));
        // A chain finds each by the spelling it was written with.
        const auto both = catenae::chain(*a) | *b;
        using first     = catenae::agc<sample, 2, bq>;
        using second    = catenae::agc<sample, 2, detect::input<bq>>;
        EXPECT_EQ(&catenae::stage<first>(both), &catenae::stage<0>(both));
        EXPECT_EQ(&catenae::stage<second>(both), &catenae::stage<1>(both));
    }

} // namespace
