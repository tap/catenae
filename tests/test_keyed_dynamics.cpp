/// @file test_keyed_dynamics.cpp
/// @brief The keyed dynamics stages (include/catenae/detect.h's `detect::key`): a key that is the
/// input is the stage it was, a mono key of each frame's larger sample is a stereo key, a filter
/// that changes nothing over a key is no filter, a flush is silence to the key, the generic
/// harness holds, and the limits the cards state.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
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
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "detect_support.h"

namespace {

    using catenae::agc;
    using catenae::agc_design;
    using catenae::agc_spec;
    using catenae::compressor;
    using catenae::compressor_design;
    using catenae::compressor_spec;
    using catenae::expander;
    using catenae::expander_design;
    using catenae::expander_spec;
    namespace detect = catenae::detect;

    using detect_test::deesser_spec;
    using detect_test::detected_t;
    using detect_test::exchange;
    using detect_test::gate_spec;
    using detect_test::in_format;
    using detect_test::in_full_scales;
    using detect_test::k_pi;
    using detect_test::k_rate;
    using detect_test::pass;
    using detect_test::programme;
    using detect_test::raw;
    using detect_test::reductions;
    using detect_test::run_keyed;
    using detect_test::run_over;

    template <typename T>
    class keyed_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double, catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(keyed_formats, formats, );

    template <typename T>
    class keyed_exact_formats : public ::testing::Test {};

    /// The formats whose detected signal is their own: a filter that changes nothing is no filter.
    using exact_formats = ::testing::Types<float, double, catenae::q15, catenae::q4_27>;
    TYPED_TEST_SUITE(keyed_exact_formats, exact_formats, );

    /// A leveler's spec whose gate a programme's bursts pass and whose gain moves within a second.
    agc_spec moving_agc_spec() {
        return agc_spec{}.with_gate_frames(480.0).with_integration_frames(2400.0);
    }

    /// Each stereo frame's sample of larger magnitude, its sign kept: a mono key with the frame's level.
    template <typename V>
    std::vector<V> larger_of(const std::vector<V>& x, std::size_t ch = 2) {
        std::vector<V> k(x.size() / ch);
        for (std::size_t f = 0; f < k.size(); ++f) {
            V      best = x[f * ch];
            double size = std::fabs(static_cast<double>(best));
            for (std::size_t c = 1; c < ch; ++c) {
                const double s = std::fabs(static_cast<double>(x[f * ch + c]));
                if (s > size) {
                    best = x[f * ch + c];
                    size = s;
                }
            }
            k[f] = best;
        }
        return k;
    }

    /// `stage` from reset over `x` with its key `k` for its first `split` frames, then by its held
    /// run, `ch` channels, in calls of the sizes `seed` draws.
    template <typename Stage, typename V>
    std::vector<V> run_then_held(const Stage& stage, const std::vector<V>& x, std::size_t ch, const std::vector<V>& k,
                                 std::size_t kch, std::size_t split, std::uint32_t seed) {
        using traits = catenae::stage_traits<Stage>;
        auto st      = std::make_unique<typename traits::state>();
        auto ws      = std::make_unique<typename traits::workspace>();
        traits::reset(stage, *st);
        std::vector<V> y(x.size(), V{});
        std::size_t    at = 0;
        for (const std::size_t n : catenae_test::splits(x.size() / ch, 211, seed)) {
            for (std::size_t f = at; f < at + n; ++f) {
                const catenae::span<const V> in(x.data() + f * ch, ch);
                const catenae::span<V>       out(y.data() + f * ch, ch);
                if (f < split) {
                    static_cast<void>(stage.run(*st, *ws, in, out, catenae::span<const V>(k.data() + f * kch, kch)));
                }
                else {
                    static_cast<void>(stage.run_held(*st, *ws, in, out));
                }
            }
            at += n;
        }
        return y;
    }

    // @relation(CAT-DETECT-007, CAT-COMPRESSOR-013, CAT-EXPANDER-013, CAT-AGC-068, scope=function)
    TYPED_TEST(keyed_formats, AKeyedStagePublishesItsKey) {
        using sample   = TypeParam;
        using detected = detected_t<sample>;
        using level    = typename compressor_design<sample>::value_type;
        using ck       = compressor<sample, 2, detect::key<1>>;
        using ek       = expander<sample, 2, detect::key<3>>;
        using ak       = agc<sample, 2, detect::key<1>>;
        using cf       = compressor<sample, 2, detect::key<2, catenae::biquad<detected, 2>>>;
        static_assert(!std::is_same<compressor<sample, 2>, compressor<sample, 2, detect::key<2>>>::value,
                      "a type of its own");
        static_assert(catenae::stage_traits<ck>::has_key && !catenae::stage_traits<ck>::has_controls, "a key");
        static_assert(std::is_same<typename ck::key_port, catenae::port<sample, 1>>::value, "its key's port");
        static_assert(std::is_same<typename ek::key_port, catenae::port<sample, 3>>::value, "a key's width is its own");
        static_assert(std::is_same<typename ak::key_port, catenae::port<sample, 1>>::value, "its key's port");
        static_assert(std::is_same<typename cf::key_port, catenae::port<sample, 2>>::value, "its key's port");
        static_assert(!catenae::stage_traits<compressor<sample, 2>>::has_key, "no key");
        static_assert(sizeof(typename catenae::stage_traits<ck>::state) == 2 * sizeof(level), "the detector alone");
        static_assert(std::is_same<typename catenae::stage_traits<ck>::workspace, catenae::no_workspace>::value,
                      "no workspace");
        static_assert(catenae::stage_traits<ck>::rests_at_zero, "at rest at zero");
        static_assert(sizeof(ck) == sizeof(compressor_design<sample>), "the design alone");
        static_assert(catenae::stage_traits<ck>::exact_latency == catenae::ratio{0, 1}, "latency 0");
        static_assert(catenae::stage_traits<cf>::exact_latency == catenae::ratio{0, 1}, "latency 0, filtered");
        static_assert(std::is_same<typename ak::design_type, agc_design<sample, 1>>::value, "the key's weights");
        static_assert(std::is_same<typename ak::detector_port, catenae::port<detected, 1>>::value, "the key's copy");
        static_assert(sizeof(typename catenae::stage_traits<ak>::state)
                          == sizeof(typename catenae::stage_traits<agc<sample, 2>>::state),
                      "the leveler's state");
    }

    // @relation(CAT-DETECT-007, CAT-COMPRESSOR-013, CAT-EXPANDER-013, CAT-AGC-068, scope=function)
    TYPED_TEST(keyed_formats, AKeyThatIsTheInputIsTheStageItWas) {
        using sample   = TypeParam;
        using detected = detected_t<sample>;
        using bq       = catenae::biquad<detected, 2>;
        const auto cd  = *compressor_design<sample>::from_spec(deesser_spec().with_makeup_db(2.0));
        const auto ed  = *expander_design<sample>::from_spec(gate_spec());
        const auto ad  = *agc_design<sample, 2>::from_spec(moving_agc_spec());
        const bq   hp(*catenae::biquad_design<detected>::from_spec(
            catenae::biquad_spec{catenae::biquad_response::highpass, 5000.0 / k_rate, 0.7071, 0.0}));
        const auto x   = programme<sample>(6000, 5);
        const auto cu  = run_over(compressor<sample, 2>(cd), x, 2, 1);
        const auto eu  = run_over(expander<sample, 2>(ed), x, 2, 1);
        const auto au  = run_over(agc<sample, 2>(ad), x, 2, 1);
        const auto cfu = run_over(compressor<sample, 2, detect::input<bq>>(cd, hp), x, 2, 1);
        const auto efu = run_over(expander<sample, 2, detect::input<bq>>(ed, hp), x, 2, 1);
        const auto afu = run_over(agc<sample, 2, bq>(ad, hp), x, 2, 1);
        for (std::uint32_t seed = 2; seed < 4; ++seed) {
            EXPECT_TRUE(
                catenae_test::bit_equal(run_keyed(compressor<sample, 2, detect::key<2>>(cd), x, 2, x, 2, seed), cu));
            EXPECT_TRUE(
                catenae_test::bit_equal(run_keyed(expander<sample, 2, detect::key<2>>(ed), x, 2, x, 2, seed), eu));
            EXPECT_TRUE(catenae_test::bit_equal(run_keyed(agc<sample, 2, detect::key<2>>(ad), x, 2, x, 2, seed), au));
            EXPECT_TRUE(catenae_test::bit_equal(
                run_keyed(compressor<sample, 2, detect::key<2, bq>>(cd, hp), x, 2, x, 2, seed), cfu));
            EXPECT_TRUE(catenae_test::bit_equal(
                run_keyed(expander<sample, 2, detect::key<2, bq>, 7>(ed, hp), x, 2, x, 2, seed), efu));
            EXPECT_TRUE(
                catenae_test::bit_equal(run_keyed(agc<sample, 2, detect::key<2, bq>>(ad, hp), x, 2, x, 2, seed), afu));
        }
        // Through a chain, its key given at the call.
        using keyed     = compressor<sample, 2, detect::key<2>>;
        const auto path = catenae::chain(keyed(cd));
        auto       mem  = std::make_unique<catenae::memory_of<decltype(path)>>();
        path.reset(mem->state);
        std::vector<raw<sample>> y(x.size());
        std::size_t              at = 0;
        for (const std::size_t n : catenae_test::splits(x.size() / 2, 300, 9)) {
            static_cast<void>(
                path.process(*mem, catenae::span<const raw<sample>>(x.data() + at * 2, n * 2),
                             catenae::span<raw<sample>>(y.data() + at * 2, n * 2),
                             catenae::key<keyed>(catenae::span<const raw<sample>>(x.data() + at * 2, n * 2))));
            at += n;
        }
        EXPECT_TRUE(catenae_test::bit_equal(y, cu));
    }

    // @relation(CAT-COMPRESSOR-013, CAT-EXPANDER-013, scope=function)
    TYPED_TEST(keyed_formats, AMonoKeyOfTheLargerSampleIsAStereoKey) {
        // The programme reaches the format's most negative word, whose magnitude is no word: a mono
        // key keeps the sample, its sign with it, and its level is the stereo frame's.
        using sample  = TypeParam;
        const auto cd = *compressor_design<sample>::from_spec(deesser_spec().with_makeup_db(2.0));
        const auto ed = *expander_design<sample>::from_spec(gate_spec());
        const auto x  = programme<sample>(6000, 7);
        const auto k1 = larger_of(x);
        for (std::uint32_t seed = 1; seed < 3; ++seed) {
            EXPECT_TRUE(
                catenae_test::bit_equal(run_keyed(compressor<sample, 2, detect::key<1>>(cd), x, 2, k1, 1, seed),
                                        run_keyed(compressor<sample, 2, detect::key<2>>(cd), x, 2, x, 2, seed)));
            EXPECT_TRUE(catenae_test::bit_equal(run_keyed(expander<sample, 2, detect::key<1>>(ed), x, 2, k1, 1, seed),
                                                run_keyed(expander<sample, 2, detect::key<2>>(ed), x, 2, x, 2, seed)));
        }
        // A key of more channels than the audio: its level is its own channels' largest.
        std::vector<raw<sample>> mono(x.size() / 2);
        for (std::size_t f = 0; f < mono.size(); ++f) {
            mono[f] = x[2 * f + 1];
        }
        std::vector<raw<sample>> three(mono.size() * 3);
        for (std::size_t f = 0; f < mono.size(); ++f) {
            three[3 * f]     = x[2 * f + 1];
            three[3 * f + 1] = x[2 * f];
            three[3 * f + 2] = raw<sample>{0};
        }
        EXPECT_TRUE(catenae_test::bit_equal(
            run_keyed(compressor<sample, 1, detect::key<3>>(cd), mono, 1, three, 3, 4),
            run_keyed(compressor<sample, 1, detect::key<1>>(cd), mono, 1, larger_of(three, 3), 1, 4)));
    }

    // @relation(CAT-DETECT-007, scope=function)
    TYPED_TEST(keyed_exact_formats, AFilterThatChangesNothingOverAKeyIsNoFilter) {
        using sample   = TypeParam;
        using detected = detected_t<sample>;
        const auto cd  = *compressor_design<sample>::from_spec(deesser_spec());
        const auto ed  = *expander_design<sample>::from_spec(gate_spec());
        const auto x   = programme<sample>(5000, 3);
        const auto k1  = larger_of(x);
        const auto c2  = run_keyed(compressor<sample, 2, detect::key<2>>(cd), x, 2, x, 2, 1);
        const auto c1  = run_keyed(compressor<sample, 2, detect::key<1>>(cd), x, 2, k1, 1, 1);
        const auto e1  = run_keyed(expander<sample, 2, detect::key<1>>(ed), x, 2, k1, 1, 1);
        using pass2    = pass<detected, 2>;
        using pass1    = pass<detected, 1>;
        for (std::uint32_t seed = 2; seed < 4; ++seed) {
            EXPECT_TRUE(catenae_test::bit_equal(
                run_keyed(compressor<sample, 2, detect::key<2, pass2>>(cd, pass2{}), x, 2, x, 2, seed), c2));
            EXPECT_TRUE(catenae_test::bit_equal(
                run_keyed(compressor<sample, 2, detect::key<1, pass1>, 7>(cd, pass1{}), x, 2, k1, 1, seed), c1));
            EXPECT_TRUE(catenae_test::bit_equal(
                run_keyed(expander<sample, 2, detect::key<1, pass1>, 5>(ed, pass1{}), x, 2, k1, 1, seed), e1));
            if constexpr (!catenae::format_traits<sample>::is_fixed_point
                          || std::is_same<sample, catenae::q4_27>::value) {
                // Not in place: the filter reads the key and writes the workspace.
                using exchanging = exchange<sample, 2>;
                EXPECT_TRUE(catenae_test::bit_equal(
                    run_keyed(compressor<sample, 2, detect::key<2, exchanging>, 5>(cd, exchanging{}), x, 2, x, 2, seed),
                    c2));
            }
        }
    }

    // @relation(CAT-DETECT-008, CAT-AGC-069, scope=function)
    TYPED_TEST(keyed_formats, AFlushIsSilenceToTheKey) {
        // After a key, the held run is the run given a key of zeros, a filter's included.
        using sample             = TypeParam;
        using detected           = detected_t<sample>;
        using bq                 = catenae::biquad<detected, 1>;
        const auto            cd = *compressor_design<sample>::from_spec(deesser_spec().with_makeup_db(2.0));
        const auto            ed = *expander_design<sample>::from_spec(gate_spec());
        const auto            ad = *agc_design<sample, 1>::from_spec(moving_agc_spec());
        const bq              hp(*catenae::biquad_design<detected>::from_spec(
            catenae::biquad_spec{catenae::biquad_response::highpass, 2000.0 / k_rate, 0.7071, 0.0}));
        const auto            x     = programme<sample>(8000, 11);
        constexpr std::size_t split = 5000;
        auto                  k     = larger_of(x);
        auto                  zeros = k;
        std::fill(zeros.begin() + split, zeros.end(), raw<sample>{0});
        auto same = [&](const auto& stage) {
            for (std::uint32_t seed = 1; seed < 3; ++seed) {
                EXPECT_TRUE(catenae_test::bit_equal(run_then_held(stage, x, 2, k, 1, split, seed),
                                                    run_keyed(stage, x, 2, zeros, 1, seed)));
            }
        };
        same(compressor<sample, 2, detect::key<1>>(cd));
        same(expander<sample, 2, detect::key<1>>(ed));
        same(agc<sample, 2, detect::key<1>>(ad));
        same(compressor<sample, 2, detect::key<1, bq>>(cd, hp));
        same(expander<sample, 2, detect::key<1, bq>, 9>(ed, hp));
        same(agc<sample, 2, detect::key<1, bq>>(ad, hp));
        if constexpr (!catenae::format_traits<sample>::is_fixed_point || std::is_same<sample, catenae::q4_27>::value) {
            // A filter not in place is fed a chunk of silence of the stage's own.
            using exchanging = exchange<sample, 1>;
            static_assert(
                sizeof(typename catenae::stage_traits<compressor<sample, 2, detect::key<1, exchanging>>>::workspace)
                    > sizeof(typename catenae::stage_traits<
                             compressor<sample, 2, detect::input<exchange<sample, 2>>>>::workspace)
                          / 2,
                "a chunk of silence beside the filter's output");
            same(compressor<sample, 2, detect::key<1, exchanging>, 7>(cd, exchanging{}));
            same(agc<sample, 2, detect::key<1, exchanging>, 7>(ad, exchanging{}));
        }
    }

    /// A key a harness drives: a slow tone with a step in level, in a format's words.
    template <typename S>
    raw<S> moving_key(std::size_t i) {
        const double a = (i / 300) % 2 == 0 ? 0.5 : 0.004;
        return in_format<S>(a * std::sin(0.031 * static_cast<double>(i)));
    }

    // @relation(CAT-DETECT-007, CAT-DETECT-008, scope=function)
    TYPED_TEST(keyed_formats, TheHarnessHolds) {
        using sample      = TypeParam;
        using detected    = detected_t<sample>;
        using bq          = catenae::biquad<detected, 1>;
        const auto moving = catenae_test::signals(moving_key<sample>);
        const auto rest   = catenae_test::signals([](std::size_t) { return raw<sample>{0}; });
        const bq   hp(*catenae::biquad_design<detected>::from_spec(
            catenae::biquad_spec{catenae::biquad_response::highpass, 2000.0 / k_rate, 0.7071, 0.0}));
        auto       holds = [&](const auto& stage) {
            EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 1000, moving));
            EXPECT_TRUE(catenae_test::counts_are_exact(stage, 2000, moving));
            EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true, 64, moving));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage, 1500, moving));
            EXPECT_TRUE(catenae_test::held_is_run_repeating(stage, moving, rest));
        };
        holds(compressor<sample, 2, detect::key<1>>(*compressor_design<sample>::from_spec(deesser_spec())));
        holds(expander<sample, 2, detect::key<1>>(*expander_design<sample>::from_spec(gate_spec())));
        holds(agc<sample, 2, detect::key<1>>(*agc_design<sample, 1>::from_spec(moving_agc_spec())));
        holds(compressor<sample, 1, detect::key<1, bq>, 13>(*compressor_design<sample>::from_spec(deesser_spec()), hp));
    }

    /// The gain of a stage's last output frame, in dB, its input a constant `a` in full scales.
    double gain_db(double out, double a) {
        return 20.0 * std::log10(out / a);
    }

    // @relation(CAT-COMPRESSOR-014, CAT-EXPANDER-014, CAT-AGC-069, scope=function)
    TYPED_TEST(keyed_formats, ASilentKeyRestsEachStage) {
        // A key of zeros for a quarter of a second, by run and by run_held: the compressor's gain is
        // its make-up and the expander's its range. Each output is read as it is made, so the
        // bare-metal legs' heaps hold the double case.
        using sample                          = TypeParam;
        constexpr std::size_t          frames = 12000;
        const double                   a      = 0.5;
        const std::vector<raw<sample>> x(frames * 2, in_format<sample>(a));
        const std::vector<raw<sample>> zero(frames, raw<sample>{0});
        const std::vector<raw<sample>> none;
        const auto   cd = *compressor_design<sample>::from_spec(compressor_spec{-30.0, 4.0, 6.0, 48.0, 4800.0, 3.0});
        const auto   ed = *expander_design<sample>::from_spec(expander_spec{-40.0, 3.0, 4.0, 40.0, 24.0, 480u, 2400.0});
        const double tolerance = catenae::format_traits<sample>::is_fixed_point ? 0.02 : 1e-4;
        for (const auto* k : {&zero, &none}) {
            const raw<sample> c = run_keyed(compressor<sample, 2, detect::key<1>>(cd), x, 2, *k, 1, 1).back();
            EXPECT_NEAR(gain_db(in_full_scales<sample>(c), a), 3.0, tolerance);
            const raw<sample> e = run_keyed(expander<sample, 2, detect::key<1>>(ed), x, 2, *k, 1, 1).back();
            EXPECT_NEAR(gain_db(in_full_scales<sample>(e), a), -40.0, tolerance);
        }
    }


    // @relation(CAT-AGC-069, scope=function)
    TYPED_TEST(keyed_formats, ASilentKeyHoldsALevelersGain) {
        // A mono leveler keyed by a tone at -29 dBFS RMS for a quarter of a second is brought up; its
        // key's silence then holds the gain, below its gate within an eighth of a second, bit for bit,
        // by run and by run_held.
        using sample               = TypeParam;
        constexpr std::size_t half = 12000;
        const auto            ad =
            *agc_design<sample, 1>::from_spec(agc_spec{-20.0, 12.0, -12.0, -50.0, 2400.0, 120.0, 1200.0, 6000.0, 0.0});
        std::vector<raw<sample>> tone(2 * half, raw<sample>{0});
        for (std::size_t f = 0; f < half; ++f) {
            tone[f] = in_format<sample>(0.05 * std::sin(2.0 * k_pi * 1000.0 * static_cast<double>(f) / k_rate));
        }
        const double                   b = 0.01;
        const std::vector<raw<sample>> y(2 * half, in_format<sample>(b));
        const std::size_t              held = half + half / 2;
        raw<sample>                    at_held{};
        {
            const auto g = run_keyed(agc<sample, 1, detect::key<1>>(ad), y, 1, tone, 1, 1);
            at_held      = g[held];
            std::printf("[ measured ] a keyed leveler: %.2f dB at its key's end, %.2f dB an eighth of a second "
                        "into silence\n",
                        gain_db(in_full_scales<sample>(g[half - 1]), b), gain_db(in_full_scales<sample>(at_held), b));
            EXPECT_GT(gain_db(in_full_scales<sample>(g[half - 1]), b), 1.0);
            for (std::size_t i = held; i < g.size(); ++i) {
                ASSERT_EQ(g[i], at_held) << i;
            }
        }
        const auto h = run_then_held(agc<sample, 1, detect::key<1>>(ad), y, 1, tone, 1, half, 1);
        for (std::size_t i = held; i < h.size(); ++i) {
            ASSERT_EQ(h[i], at_held) << i;
        }
    }


    // @relation(CAT-COMPRESSOR-015, scope=function)
    TEST(keyed, AKeyOutOfTimeLetsATransientThrough) {
        // A kick ducking a bass, the kick also in the audio; the key `lag` frames after the audio, made
        // by a path with a latency of its own. A hard compressor: the peak over the audio's kick's first
        // 20 ms against the key in time.
        constexpr std::size_t frames = 24000;
        constexpr std::size_t at     = 12000;
        auto                  kick   = [](double t) {
            return t < 0.0 ? 0.0
                                              : 0.5 * std::exp(-t / 0.05)
                                 * std::sin(2.0 * k_pi * 60.0 * t * (1.0 + 2.0 * std::exp(-t / 0.01)));
        };
        const auto cd   = *compressor_design<float>::from_spec(compressor_spec{-30.0, 20.0, 0.0, 48.0, 4800.0, 0.0});
        double     base = 0.0;
        for (const int lag : {0, 16, 64}) {
            std::vector<float> key(frames);
            std::vector<float> x(frames * 2);
            for (std::size_t f = 0; f < frames; ++f) {
                const double t = (static_cast<double>(f) - at) / k_rate;
                key[f]         = static_cast<float>(kick(t - lag / k_rate));
                const double s = kick(t) + 0.1 * std::sin(2.0 * k_pi * 55.0 * static_cast<double>(f) / k_rate);
                x[2 * f] = x[2 * f + 1] = static_cast<float>(s);
            }
            const auto y    = run_keyed(compressor<float, 2, detect::key<1>>(cd), x, 2, key, 1, 1);
            double     peak = 0.0;
            for (std::size_t f = at; f < at + 960; ++f) {
                peak = std::max(peak, std::fabs(static_cast<double>(y[2 * f])));
            }
            if (lag == 0) {
                base = peak;
                continue;
            }
            const double over = 20.0 * std::log10(peak / base);
            std::printf("[ measured ] a key %d frames late: the transient %.2f dB above the key in time\n", lag, over);
            EXPECT_GT(over, lag == 16 ? 3.0 : 10.0);
#if !defined(CATENAE_TEST_EMULATED)
            // The requirement's figures, to their last digit.
            EXPECT_NEAR(over, lag == 16 ? 4.26 : 11.33, 0.005) << lag;
#endif
        }
    }

    // @relation(CAT-COMPRESSOR-016, CAT-EXPANDER-015, scope=function)
    TEST(keyed, AFlushBehindAMatchedLatencyDetectsSilence) {
        // A delay of 300 frames ahead of the stage, its key delayed by the caller to match
        // (latency_before); a hit of 200 frames at -6 dBFS begins 250 frames before the input ends
        // and comes out in the flush, detected against a silent key. Against it, the same chain given
        // 300 frames more of input, silent, and the hit's key with them.
        constexpr std::size_t frames = 12000;
        constexpr std::size_t lag    = 300;
        constexpr std::size_t hit    = frames - 250;
        std::vector<float>    x((frames + lag) * 2, 0.0f);
        for (std::size_t f = 0; f < 200; ++f) {
            const auto v = static_cast<float>(0.5 * std::sin(2.0 * k_pi * 1000.0 * static_cast<double>(f) / k_rate));
            x[(hit + f) * 2] = x[(hit + f) * 2 + 1] = v;
        }
        std::vector<float> key(frames + lag, 0.0f);
        for (std::size_t f = lag; f < frames + lag; ++f) {
            key[f] = x[(f - lag) * 2];
        }
        // The level of the hit's 200 frames, which the stage sees at frames + 50, against the hit's.
        auto level = [&](const std::vector<float>& y, std::size_t first) {
            double p = 0.0;
            double q = 0.0;
            for (std::size_t f = 0; f < 200; ++f) {
                p += static_cast<double>(y[(first + f) * 2]) * static_cast<double>(y[(first + f) * 2]);
                q += static_cast<double>(x[(hit + f) * 2]) * static_cast<double>(x[(hit + f) * 2]);
            }
            return 10.0 * std::log10(p / q);
        };
        auto both = [&](const auto& stage) {
            using stage_t   = std::remove_cv_t<std::remove_reference_t<decltype(stage)>>;
            const auto path = catenae::delay<float, 2, lag>{} | stage;
            EXPECT_EQ(path.template latency_before<stage_t>().nominal, static_cast<float>(lag));
            auto mem = std::make_unique<catenae::memory_of<decltype(path)>>();
            path.reset(mem->state);
            std::vector<float> y(frames * 2);
            std::vector<float> tail(lag * 2);
            static_cast<void>(path.process(*mem, catenae::span<const float>(x.data(), frames * 2),
                                           catenae::span<float>(y),
                                           catenae::key<stage_t>(catenae::span<const float>(key.data(), frames))));
            const std::size_t written = path.flush(*mem, catenae::span<float>(tail));
            EXPECT_EQ(written, lag);
            path.reset(mem->state);
            std::vector<float> given((frames + lag) * 2);
            static_cast<void>(path.process(*mem, catenae::span<const float>(x), catenae::span<float>(given),
                                           catenae::key<stage_t>(key)));
            return std::array<double, 2>{level(tail, 50), level(given, frames + 50)};
        };
        const auto gate = *expander_design<float>::from_spec(expander_spec{-40.0, 10.0, 0.0, 60.0, 24.0, 480u, 2400.0});
        const auto duck = *compressor_design<float>::from_spec(compressor_spec{-40.0, 8.0, 6.0, 480.0, 14400.0, 0.0});
        const auto gated  = both(expander<float, 2, detect::key<1>>(gate));
        const auto ducked = both(compressor<float, 2, detect::key<1>>(duck));
        std::printf("[ measured ] in a flush behind a matched latency, its key silent: a gate %.2f dB (%.2f given its "
                    "key), a ducker %.2f dB (%.2f given its key)\n",
                    gated[0], gated[1], ducked[0], ducked[1]);
        // The gate stays closed where its key would have opened it, and the ducker does not duck.
        EXPECT_LT(gated[0], -50.0);
        EXPECT_GT(gated[1], -6.0);
        EXPECT_GT(ducked[0], -0.5);
        EXPECT_LT(ducked[0], 0.5);
        EXPECT_LT(ducked[1], -3.0);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirements' figures, to their last digit: the gate 60 dB down in the flush and
        // 2.16 dB given its key, the ducker 4.31 dB given its key.
        EXPECT_NEAR(gated[0], -60.0, 0.5);
        EXPECT_NEAR(gated[1], -2.16, 0.005);
        EXPECT_NEAR(ducked[1], -4.31, 0.005);
#endif
    }

    // @relation(CAT-DETECT-007, CAT-COMPRESSOR-010, CAT-EXPANDER-010, scope=function)
    TEST(keyed, AFiltersLatencyOverAKeyDelaysTheDetection) {
        constexpr std::size_t lag = 16;
        using delayed             = catenae::delay<float, 1, lag>;
        const auto         x      = programme<float>(5000, 6);
        const auto         k      = larger_of(x);
        std::vector<float> late(k.size(), 0.0f);
        std::copy(k.begin(), k.end() - lag, late.begin() + lag);
        const auto cd = *compressor_design<float>::from_spec(deesser_spec());
        const auto ed = *expander_design<float>::from_spec(gate_spec());
        EXPECT_TRUE(catenae_test::bit_equal(
            run_keyed(compressor<float, 2, detect::key<1, delayed>>(cd, delayed{}), x, 2, k, 1, 1),
            run_keyed(compressor<float, 2, detect::key<1>>(cd), x, 2, late, 1, 1)));
        EXPECT_TRUE(catenae_test::bit_equal(
            run_keyed(expander<float, 2, detect::key<1, delayed>>(ed, delayed{}), x, 2, k, 1, 1),
            run_keyed(expander<float, 2, detect::key<1>>(ed), x, 2, late, 1, 1)));
    }

    template <typename T>
    class keyed_floating : public ::testing::Test {};

    using floating = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(keyed_floating, floating, );

    // @relation(CAT-AGC-070, scope=function)
    TYPED_TEST(keyed_floating, AMonoKeyOfAStereoProgrammeReadsLow) {
        // A programme the same on both channels: its mono key's power is half the programme's, so
        // the keyed leveler settles 3.01 dB higher; a weight of 2 on the key restores it, bit for
        // bit, and a key's channel weighed 0 is left out.
        using sample                 = TypeParam;
        constexpr std::size_t frames = 12000;
        std::vector<sample>   x(frames * 2);
        std::vector<sample>   k(frames);
        for (std::size_t f = 0; f < frames; ++f) {
            k[f]     = static_cast<sample>(0.02 * std::sin(2.0 * k_pi * 440.0 * static_cast<double>(f) / k_rate));
            x[2 * f] = x[2 * f + 1] = k[f];
        }
        const auto spec = agc_spec{-20.0, 20.0, -20.0, -60.0, 600.0, 30.0, 300.0, 1500.0, 0.0};
        sample     unkeyed{};
        {
            const auto plain = run_over(agc<sample, 2>(*agc_design<sample, 2>::from_spec(spec)), x, 2, 1);
            EXPECT_TRUE(catenae_test::bit_equal(
                run_keyed(agc<sample, 2, detect::key<1>>(*agc_design<sample, 1>::from_spec(spec, {2.0})), x, 2, k, 1,
                          1),
                plain));
            unkeyed = plain.back();
        }
        const auto low =
            run_keyed(agc<sample, 2, detect::key<1>>(*agc_design<sample, 1>::from_spec(spec)), x, 2, k, 1, 1);
        const double reads = 20.0 * std::log10(static_cast<double>(low.back()) / static_cast<double>(unkeyed));
        std::printf("[ measured ] a mono key of a stereo programme: the keyed leveler %.4f dB above the unkeyed\n",
                    reads);
        EXPECT_NEAR(reads, 3.0103, 0.01);
        // A stereo key whose second channel is weighed 0 is its first channel alone.
        std::vector<sample> k2(frames * 2);
        for (std::size_t f = 0; f < frames; ++f) {
            k2[2 * f]     = k[f];
            k2[2 * f + 1] = static_cast<sample>(0.5);
        }
        EXPECT_TRUE(catenae_test::bit_equal(
            run_keyed(agc<sample, 2, detect::key<2>>(*agc_design<sample, 2>::from_spec(spec, {1.0, 0.0})), x, 2, k2, 2,
                      1),
            low));
    }

    // @relation(CAT-EXPANDER-016, scope=function)
    TYPED_TEST(keyed_formats, AnOpenExpanderAtRestIsItsInput) {
        // Its key loud, the expander opens and comes to rest: the frame is its input, bit for bit.
        using sample                          = TypeParam;
        constexpr std::size_t          frames = 4800;
        const auto                     ed     = *expander_design<sample>::from_spec(gate_spec());
        const auto                     x      = programme<sample>(frames, 13);
        const std::vector<raw<sample>> loud(frames, in_format<sample>(0.5));
        const auto                     y = run_keyed(expander<sample, 2, detect::key<1>>(ed), x, 2, loud, 1, 1);
        for (std::size_t i = 2 * 2400; i < y.size(); ++i) {
            ASSERT_EQ(y[i], x[i]) << i;
        }
    }

} // namespace
