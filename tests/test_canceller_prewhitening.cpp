/// @file test_canceller_prewhitening.cpp
/// @brief The prewhitened canceller (include/catenae/canceller.h): the stage with each policy and
/// either core, the `pem_afc` lines, each microphone its own model, a held filter, and a
/// non-finite sample.
//
// Copyright 2026 Timothy Place
//
// MuTap's `pem_afc` (include/mutap/pem_afc.h at c6ce7a7, NOTICE.md) is a canceller that cancels on
// the raw pair and adapts on the pair a model of its residual prewhitens; its lines are matched bit
// for bit, its designs given as the tables they ran, but its residual scene's, which is catenae's own
// since the pitch search went by transform (docs/design/cancellers.md 12.8). Which leg runs a check, and where a pin
// holds, is tests/support/cancellers/battery.h's.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "canceller_fingerprints.h"
#include "cancellers/battery.h"
#include "cancellers/loop_battery.h"
#include "catenae/canceller.h"
#include "catenae_test/harness.h"

namespace {

    template <typename T>
    class canceller_prewhitening_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(canceller_prewhitening_formats,
                     formats, ); // the empty name generator: Clang asks for the third argument

    namespace cn = catenae_test::cancellers;
    using catenae::kalman;
    using catenae::nlms;
    using catenae::prewhitening_numbers;
    using cn::memory;
    using cn::noise;
    using cn::run_in;
    using cn::same_bits;

    /// A small speech cascade: order 8, lags of 8 to 30 frames, a window of 64.
    template <typename S>
    using small_speech = catenae::speech_prewhitening<S, 8, 30, 64>;

    /// A small plain predictor: order 8 over 64 frames.
    template <typename S>
    using small_lpc = catenae::lpc_prewhitening<S, 8, 64>;

    /// A small warped predictor: order 8 over 64 frames.
    template <typename S>
    using small_warped = catenae::warped_prewhitening<S, 8, 64>;

    template <typename S>
    prewhitening_numbers<S> small_speech_numbers() {
        return {8u, S(1e-4), 64u, 8u, 30u, S(0.9), S(0.3), S(0)};
    }


    template <typename S>
    prewhitening_numbers<S> small_lpc_numbers() {
        return {8u, S(1e-4), 64u, 0u, 0u, S(0), S(0), S(0)};
    }


    template <typename S>
    prewhitening_numbers<S> small_warped_numbers() {
        return {8u, S(1e-4), 64u, 0u, 0u, S(0), S(0), S(0.5)};
    }


    /// Whether hop `blk` of an output of `values` a frame is finite.
    template <typename S>
    bool finite_hop(const std::vector<S>& out, std::size_t blk, std::size_t hop, std::size_t values) {
        for (std::size_t i = blk * hop * values; i < (blk + 1) * hop * values; ++i) {
            if (!std::isfinite(out[i])) {
                return false;
            }
        }
        return true;
    }


    /// `n` values of `v` from `at`.
    template <typename S>
    std::vector<S> slice(const std::vector<S>& v, std::size_t at, std::size_t n) {
        return std::vector<S>(v.begin() + static_cast<std::ptrdiff_t>(at),
                              v.begin() + static_cast<std::ptrdiff_t>(at + n));
    }


    /// One reference and the microphone hearing it through a short path, with noise: a scene the
    /// filter adapts to, `frames` frames of it.
    template <typename S>
    std::vector<S> echo_scene(std::size_t frames, std::uint32_t seed) {
        const std::vector<S> x = noise<S>(frames, seed);
        const std::vector<S> v = noise<S>(frames, seed + 1);
        std::vector<S>       in(2 * frames);
        for (std::size_t f = 0; f < frames; ++f) {
            const S d     = S(0.6) * x[f] + (f >= 3 ? S(-0.3) * x[f - 3] : S(0)) + (f >= 9 ? S(0.1) * x[f - 9] : S(0));
            in[2 * f]     = x[f];
            in[2 * f + 1] = d + S(0.05) * v[f];
        }
        return in;
    }

    // ------------------------------------------------------------------------------ the stage

    // Each policy over either core is a segmented stage, its counts exact, any split of a call the
    // same bits, at one and at two references and microphones.
    // @relation(CAT-CANCELLER-001, CAT-CANCELLER-028, scope=function)
    TYPED_TEST(canceller_prewhitening_formats, ItIsAStageOfBlocks) {
        using sample = TypeParam;
        using one    = catenae::canceller<sample, 1, 1, 16, 3, kalman, small_speech<sample>>;
        using two    = catenae::canceller<sample, 2, 2, 16, 2, nlms, small_lpc<sample>>;
        using three  = catenae::canceller<sample, 1, 2, 16, 3, kalman, small_warped<sample>>;
        const one   a{one::design_type::from_table(cn::kalman_defaults<sample>(), small_speech_numbers<sample>())};
        const two   b{two::design_type::from_table(cn::nlms_defaults<sample>(), small_lpc_numbers<sample>())};
        const three c{three::design_type::from_table(cn::kalman_defaults<sample>(), small_warped_numbers<sample>())};
        static_assert(catenae::is_stage<one>::value && catenae::is_stage<two>::value && catenae::is_stage<three>::value,
                      "a stage");
        EXPECT_TRUE(catenae_test::reset_ignores_storage(a));
        EXPECT_TRUE(catenae_test::counts_are_exact(a));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(a, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(a));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(b));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(b));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(c));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(c));
    }

    // With prewhitening the canceller still cancels on the raw pair: the references pass, and each
    // residual is its microphone less its estimate.
    // @relation(CAT-CANCELLER-002, CAT-CANCELLER-028, scope=function)
    TYPED_TEST(canceller_prewhitening_formats, TheReferencesPassAndTheResidualIsTheMicrophoneLessTheEstimate) {
        using sample  = TypeParam;
        using stage_t = catenae::canceller<sample, 2, 1, 16, 2, kalman, small_speech<sample>>;
        const stage_t c{
            stage_t::design_type::from_table(cn::kalman_defaults<sample>(), small_speech_numbers<sample>())};
        memory<stage_t>           m(c);
        const std::vector<sample> in  = noise<sample>(16 * 20 * 3, 5);
        const std::vector<sample> out = run_in(c, m, in, 16);
        ASSERT_EQ(out.size(), 16u * 20u * 4u);
        for (std::size_t f = 0; f < 16 * 20; ++f) {
            EXPECT_TRUE(same_bits(out[f * 4], in[f * 3]) && same_bits(out[f * 4 + 1], in[f * 3 + 1])) << f;
            EXPECT_TRUE(same_bits(out[f * 4 + 2], sample(in[f * 3 + 2] - out[f * 4 + 3]))) << f;
        }
    }

    // Each microphone fits its own model to its own residual and adapts on its own prewhitened
    // pair: two microphones are each what one alone writes.
    // @relation(CAT-CANCELLER-028, scope=function)
    TYPED_TEST(canceller_prewhitening_formats, EachMicrophoneIsItsOwn) {
        using sample                    = TypeParam;
        using one                       = catenae::canceller<sample, 1, 1, 32, 3, kalman, small_speech<sample>>;
        using two                       = catenae::canceller<sample, 1, 2, 32, 3, kalman, small_speech<sample>>;
        using one_n                     = catenae::canceller<sample, 1, 1, 32, 3, nlms, small_warped<sample>>;
        using two_n                     = catenae::canceller<sample, 1, 2, 32, 3, nlms, small_warped<sample>>;
        const std::vector<sample> scene = echo_scene<sample>(32 * 60, 7);
        const std::vector<sample> other = echo_scene<sample>(32 * 60, 17);
        std::vector<sample>       in0(32 * 60 * 2);
        std::vector<sample>       in1(32 * 60 * 2);
        std::vector<sample>       both(32 * 60 * 3);
        for (std::size_t f = 0; f < 32 * 60; ++f) {
            in0[f * 2] = in1[f * 2] = both[f * 3] = scene[f * 2];
            in0[f * 2 + 1] = both[f * 3 + 1] = scene[f * 2 + 1];
            in1[f * 2 + 1] = both[f * 3 + 2] = sample(0.5) * scene[f * 2 + 1] + sample(0.25) * other[f * 2 + 1];
        }
        auto check = [&](const auto& a, const auto& b) {
            using a_t = std::remove_const_t<std::remove_reference_t<decltype(a)>>;
            using b_t = std::remove_const_t<std::remove_reference_t<decltype(b)>>;
            memory<a_t>               m0(a);
            memory<a_t>               m1(a);
            memory<b_t>               mb(b);
            const std::vector<sample> o0 = run_in(a, m0, in0, 32);
            const std::vector<sample> o1 = run_in(a, m1, in1, 32);
            const std::vector<sample> ob = run_in(b, mb, both, 32);
            for (std::size_t f = 0; f < 32 * 60; ++f) {
                ASSERT_TRUE(same_bits(ob[f * 5 + 1], o0[f * 3 + 1]) && same_bits(ob[f * 5 + 3], o0[f * 3 + 2])) << f;
                ASSERT_TRUE(same_bits(ob[f * 5 + 2], o1[f * 3 + 1]) && same_bits(ob[f * 5 + 4], o1[f * 3 + 2])) << f;
            }
        };
        check(one{one::design_type::from_table(cn::kalman_defaults<sample>(), small_speech_numbers<sample>())},
              two{two::design_type::from_table(cn::kalman_defaults<sample>(), small_speech_numbers<sample>())});
        check(one_n{one_n::design_type::from_table(cn::nlms_defaults<sample>(), small_warped_numbers<sample>())},
              two_n{two_n::design_type::from_table(cn::nlms_defaults<sample>(), small_warped_numbers<sample>())});
    }

    // The prewhitened canceller learns the path: on the scene above its path's error falls well
    // below the path's own energy.
    // @relation(CAT-CANCELLER-028, scope=function)
    TYPED_TEST(canceller_prewhitening_formats, ItFindsThePathOnTheRawPair) {
        using sample  = TypeParam;
        using stage_t = catenae::canceller<sample, 1, 1, 16, 2, kalman, small_lpc<sample>>;
        const stage_t   c{stage_t::design_type::from_table(cn::kalman_defaults<sample>(), small_lpc_numbers<sample>())};
        memory<stage_t> m(c);
        static_cast<void>(run_in(c, m, echo_scene<sample>(16 * 400, 3), 16));
        std::vector<sample> taps(32);
        stage_t::path(*m.state, *m.workspace, 0, 0, taps);
        std::vector<double> truth(32, 0.0);
        truth[0]           = 0.6;
        truth[3]           = -0.3;
        truth[9]           = 0.1;
        const double error = cn::misalignment_db(truth, taps);
        std::printf("[ canceller prewhitening ] %s: the path's misalignment after 400 hops, %.2f dB\n",
                    std::is_same<sample, float>::value ? "float" : "double", error);
        EXPECT_LT(error, -20.0);
    }

    // Held, the canceller cancels with what it holds on the raw pair, and nothing it holds moves:
    // not its path, not its model's window.
    // @relation(CAT-CANCELLER-010, CAT-CANCELLER-028, scope=function)
    TYPED_TEST(canceller_prewhitening_formats, AHeldFilterCancelsOnTheRawPairAndHoldsItsModel) {
        using sample          = TypeParam;
        using stage_t         = catenae::canceller<sample, 1, 1, 16, 2, nlms, small_speech<sample>>;
        auto          numbers = cn::nlms_defaults<sample>();
        const stage_t learning{stage_t::design_type::from_table(numbers, small_speech_numbers<sample>())};
        numbers.adapt = false;
        const stage_t             held{stage_t::design_type::from_table(numbers, small_speech_numbers<sample>())};
        memory<stage_t>           m(learning);
        const std::vector<sample> scene = echo_scene<sample>(16 * 80, 9);
        static_cast<void>(run_in(learning, m, slice(scene, 0, 16 * 60 * 2), 16));
        const auto                before = std::make_unique<typename stage_t::state>(*m.state);
        const std::vector<sample> rest   = slice(scene, 16 * 60 * 2, 16 * 20 * 2);
        const std::vector<sample> out    = run_in(held, m, rest, 16);
        std::vector<sample>       a(32);
        std::vector<sample>       b(32);
        stage_t::path(*before, *m.workspace, 0, 0, a);
        stage_t::path(*m.state, *m.workspace, 0, 0, b);
        EXPECT_EQ(std::memcmp(a.data(), b.data(), a.size() * sizeof(sample)), 0);
        EXPECT_EQ(std::memcmp(before->analysis.data(), m.state->analysis.data(), sizeof(m.state->analysis)), 0);
        EXPECT_EQ(std::memcmp(before->whitened.data(), m.state->whitened.data(), sizeof(m.state->whitened)), 0);
        for (std::size_t f = 0; f < 16 * 20; ++f) {
            EXPECT_TRUE(same_bits(out[f * 3 + 1], sample(rest[f * 2 + 1] - out[f * 3 + 2]))) << f;
        }
    }

    // A non-finite microphone sample reaches the prewhitened core through the residual's window:
    // the flag is set by its hop and stays until reset.
    // @relation(CAT-CANCELLER-009, CAT-CANCELLER-016, scope=function)
    TYPED_TEST(canceller_prewhitening_formats, ANonFiniteSampleIsFlagged) {
        using sample  = TypeParam;
        using stage_t = catenae::canceller<sample, 1, 1, 16, 2, kalman, small_speech<sample>>;
        const stage_t c{
            stage_t::design_type::from_table(cn::kalman_defaults<sample>(), small_speech_numbers<sample>())};
        memory<stage_t>     m(c);
        std::vector<sample> in          = echo_scene<sample>(16 * 12, 19);
        in[(16 * 4 + 5) * 2 + 1]        = std::numeric_limits<sample>::quiet_NaN();
        const std::vector<sample> first = run_in(c, m, slice(in, 0, 16 * 4 * 2), 16);
        EXPECT_FALSE(stage_t::reading(*m.state).microphones[0].non_finite);
        const std::vector<sample> rest = run_in(c, m, slice(in, 16 * 4 * 2, 16 * 8 * 2), 16);
        EXPECT_TRUE(stage_t::reading(*m.state).microphones[0].non_finite);
        EXPECT_FALSE(finite_hop(rest, 0, 16, 3));
        c.reset(*m.state);
        EXPECT_FALSE(stage_t::reading(*m.state).microphones[0].non_finite);
        const std::vector<sample> again = run_in(c, m, slice(in, 0, 16 * 4 * 2), 16);
        EXPECT_EQ(std::memcmp(again.data(), first.data(), first.size() * sizeof(sample)), 0);
    }

    // ------------------------------------------------------------------------- MuTap's lines

#if CATENAE_TEST_CANCELLER_LINES // MuTap's lines: Hexagon and the M55's legs run them under QEMU
    // The `pem_afc` line, its residual alone, catenae's own since the pitch search went by transform,
    // and MuTap's lines of the corpus through `pem_afc` on the Kalman core behind the speech cascade,
    // on the NLMS core behind the plain predictor, and on the Kalman core behind the warped predictor.
    // @relation(CAT-CANCELLER-029, scope=function)
    TYPED_TEST(canceller_prewhitening_formats, ItWritesItsPrewhitenedLines) {
        using sample = TypeParam;
        {
            using stage_t = catenae::canceller<sample, 1, 1, 256, 8, nlms, cn::speech_whitening<sample>>;
            const stage_t c{
                stage_t::design_type::from_table(cn::nlms_defaults<sample>(), cn::speech_numbers<sample>())};
            cn::expect_pin<sample>(cn::pin_pem_afc, cn::residual_line(c));
        }
        {
            using stage_t = catenae::canceller<sample, 1, 1, 256, 8, kalman, cn::speech_whitening<sample>>;
            const stage_t c{
                stage_t::design_type::from_table(cn::kalman_defaults<sample>(), cn::speech_numbers<sample>())};
            cn::expect_pin<sample>(cn::pin_pem_afc_kalman, cn::corpus_line(cn::scene::corpus, c));
        }
        {
            using stage_t = catenae::canceller<sample, 1, 1, 128, 8, nlms, catenae::lpc_prewhitening<sample, 16, 1024>>;
            auto numbers  = cn::nlms_defaults<sample>();
            numbers.ipc_step_scaling = true;
            const prewhitening_numbers<sample> plain{12u, sample(1e-3), 1024u, 0u, 0u, sample(0), sample(0), sample(0)};
            const stage_t                      c{stage_t::design_type::from_table(numbers, plain)};
            cn::expect_pin<sample>(cn::pin_pem_afc_lpc, cn::corpus_line(cn::scene::corpus, c));
        }
        {
            using stage_t = catenae::canceller<sample, 1, 1, 256, 8, kalman, cn::warped_whitening<sample>>;
            const stage_t c{
                stage_t::design_type::from_table(cn::kalman_defaults<sample>(), cn::warped_numbers<sample>())};
            cn::expect_pin<sample>(cn::pin_pem_afc_warped, cn::corpus_line(cn::scene::corpus, c));
        }
    }
#endif

} // namespace
