/// @file test_key.cpp
/// @brief A stage's key, the chain's entry that passes it and the holders that carry it
/// (include/catenae/port.h, stage_traits.h, chain.h, steady.h; docs/contracts/control.md).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/port.h"
#include "catenae/steady.h"
#include "catenae/unit.h"
#include "catenae_fixtures/controlled.h"
#include "catenae_fixtures/keyed.h"
#include "catenae_fixtures/stages.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"

namespace {

    using catenae_fixtures::added;
    using catenae_fixtures::ducked;
    namespace unit = catenae::unit;

    /// Frames of `ch` channels, each value distinct.
    std::vector<float> ramp_input(std::size_t frames, std::size_t ch, float from) {
        std::vector<float> in(frames * ch);
        for (std::size_t i = 0; i < in.size(); ++i) {
            in[i] = from + (0.001f * static_cast<float>(i % 997)) - (0.0007f * static_cast<float>(i % 13));
        }
        return in;
    }

    bool same_bits(const std::vector<float>& a, const std::vector<float>& b) {
        return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
    }

    /// What `strip` writes from reset over `in` and `key`, in calls of the sizes `sizes` repeats.
    template <typename Strip, typename Stage>
    std::vector<float> keyed_output(const Strip& strip, const std::vector<float>& in, const std::vector<float>& key,
                                    std::initializer_list<std::size_t> sizes) {
        constexpr std::size_t ch     = Strip::input_port::values_per_frame;
        constexpr std::size_t k      = Stage::key_port::values_per_frame;
        const std::size_t     frames = in.size() / ch;
        std::vector<float>    out(in.size());
        auto                  m = std::make_unique<catenae::memory_of<Strip>>();
        strip.reset(m->state);
        std::size_t at = 0;
        auto        n  = sizes.begin();
        while (at < frames) {
            const std::size_t take = std::min(*n, frames - at);
            static_cast<void>(
                strip.process(*m, catenae::span<const float>(in.data() + (at * ch), take * ch),
                              catenae::span<float>(out.data() + (at * ch), take * ch),
                              catenae::key<Stage>(catenae::span<const float>(key.data() + (at * k), take * k))));
            at += take;
            n = (n + 1 == sizes.end()) ? sizes.begin() : n + 1;
        }
        return out;
    }


    // @relation(CAT-STAGE-020, CAT-CONTROL-012, CAT-PORT-005, scope=function)
    TEST(key, TheTraitsFoldAKeyFirst) {
        using stage_t = added<float, 2, 1>;
        using traits  = catenae::stage_traits<stage_t>;
        using entry   = catenae::keyed<catenae::port<float, 1>>;
        static_assert(traits::has_key && !traits::has_controls && !traits::publishes_members, "a key and no control");
        static_assert(std::is_same<traits::controls, catenae::control_list<catenae::control_at<stage_t, entry>>>::value,
                      "its key, an entry of its list");
        static_assert(entry::values_per_frame == 1 && entry::kind == catenae::signal_kind::audio
                          && std::is_same<entry::unit_type, catenae::key_kind>::value,
                      "audio, its channels' values a frame, of no unit");
        static_assert(catenae::keyed<catenae::port<float, 3>>::values_per_frame == 3, "a key of three channels");
        // With a control, the key first.
        using both = catenae::stage_traits<ducked<2, 1>>;
        static_assert(both::has_key && both::has_controls, "a key and a control");
        static_assert(
            std::is_same<both::controls,
                         catenae::control_list<
                             catenae::control_at<ducked<2, 1>, entry>,
                             catenae::control_at<ducked<2, 1>, catenae::control_port<float, unit::level>>>>::value,
            "the key, then each control");
        static_assert(!catenae::stage_traits<catenae::gain<float, 2>>::has_key, "a stage without takes none");
        static_assert(!catenae::stage_traits<catenae_fixtures::swept<2>>::has_key
                          && catenae::stage_traits<catenae_fixtures::swept<2>>::has_controls,
                      "a control is not a key");
    }


    /// A q31 stage keyed by Q4.27: both 32-bit words, so the key is in its stage's storage.
    struct q4_27_keyed : added<catenae::q31, 1, 1> {
        using key_port = catenae::port<catenae::q4_27, 1>;
    };


    // @relation(CAT-CONTROL-012, scope=function)
    TEST(key, AKeyIsInItsStagesStorage) {
        static_assert(catenae::stage_traits<q4_27_keyed>::has_key, "a Q4.27 key to a q31 stage");
        static_assert(catenae::stage_traits<added<catenae::q15, 2, 2>>::has_key, "and a q15 key to a q15 stage");
    }


    // @relation(CAT-CONTROL-003, CAT-CONTROL-016, scope=function)
    TEST(key, WhatCarriesAKeyPublishesIt) {
        struct duck;
        using stage_t = added<float, 2, 1>;
        using entry   = catenae::keyed<catenae::port<float, 1>>;
        using strip   = decltype(catenae::gain<float, 2>{1.0f, 0} | stage_t{});
        static_assert(catenae::stage_traits<strip>::has_key && !catenae::stage_traits<strip>::has_controls,
                      "a chain carries it");
        static_assert(std::is_same<catenae::stage_traits<strip>::controls,
                                   catenae::control_list<catenae::control_at<stage_t, entry>>>::value,
                      "as its stage's entry");
        using named_t = catenae::named<duck, stage_t>;
        static_assert(std::is_same<catenae::stage_traits<named_t>::controls,
                                   catenae::control_list<catenae::control_at<named_t, entry>>>::value,
                      "named, found by its name");
        using config_t = decltype(stage_t{} | catenae_fixtures::segmented_stage<2, 16>{});
        static_assert(catenae::stage_traits<catenae::steady<config_t>>::has_key,
                      "steady, ahead of its segmented stage");
    }


    // @relation(CAT-CONTROL-013, scope=function)
    TEST(key, AChainHandsEachStageItsKeyAFrameAtATime) {
        using stage_t             = added<float, 2, 2>;
        constexpr auto     strip  = catenae::gain<float, 2>{0.5f, 0} | stage_t{};
        const std::size_t  frames = 1200;
        std::vector<float> in     = ramp_input(frames, 2, 0.25f);
        std::vector<float> key    = ramp_input(frames, 2, -0.5f);
        const auto         whole  = keyed_output<decltype(strip), stage_t>(strip, in, key, {frames});
        // Each channel its own key channel, and half the key's frame before.
        for (std::size_t f = 1; f < frames; f += 97) {
            for (std::size_t c = 0; c < 2; ++c) {
                const float expected = catenae_fixtures::key_sum<float>::of(0.5f * in[(f * 2) + c], key[(f * 2) + c],
                                                                            key[((f - 1) * 2) + c]);
                ASSERT_EQ(whole[(f * 2) + c], expected) << "frame " << f << ", channel " << c;
            }
        }
        // In uneven calls, and in a chain of its own chunk of 16, the same bits.
        EXPECT_TRUE(same_bits(whole, keyed_output<decltype(strip), stage_t>(strip, in, key, {1, 7, 64, 513, 3, 2})));
        const auto chunked = catenae::with_chunk<16>(strip);
        EXPECT_TRUE(same_bits(whole, keyed_output<decltype(chunked), stage_t>(chunked, in, key, {1, 100, 33})));
    }


    // @relation(CAT-CONTROL-013, scope=function)
    TEST(key, AMonoKeyReachesEveryChannel) {
        using stage_t             = added<float, 2, 1>;
        constexpr auto     strip  = catenae::chain(stage_t{});
        const std::size_t  frames = 300;
        std::vector<float> in     = ramp_input(frames, 2, 0.1f);
        std::vector<float> key    = ramp_input(frames, 1, 0.3f);
        const auto         out    = keyed_output<decltype(strip), stage_t>(strip, in, key, {29, 5});
        for (std::size_t f = 1; f < frames; ++f) {
            for (std::size_t c = 0; c < 2; ++c) {
                ASSERT_EQ(out[(f * 2) + c], catenae_fixtures::key_sum<float>::of(in[(f * 2) + c], key[f], key[f - 1]))
                    << "frame " << f << ", channel " << c;
            }
        }
    }


    // @relation(CAT-CONTROL-013, CAT-CONTROL-003, scope=function)
    TEST(key, AKeyAndAControlStandInEitherOrder) {
        struct duck;
        constexpr auto           strip  = catenae::gain<float, 2>{1.0f, 0} | catenae::named<duck, ducked<2, 1>>{};
        const std::size_t        frames = 200;
        const std::vector<float> in     = ramp_input(frames, 2, 0.2f);
        const std::vector<float> key    = ramp_input(frames, 1, 0.1f);
        std::vector<float>       level(frames);
        for (std::size_t i = 0; i < frames; ++i) {
            level[i] = 0.5f + (0.01f * static_cast<float>(i % 37));
        }
        std::vector<float> first(frames * 2);
        std::vector<float> second(frames * 2);
        auto               m = std::make_unique<catenae::memory_of<decltype(strip)>>();
        strip.reset(m->state);
        static_cast<void>(strip.process(*m, catenae::span<const float>(in), catenae::span<float>(first),
                                        catenae::key<duck>(key), catenae::control<duck, unit::level>(level)));
        strip.reset(m->state);
        static_cast<void>(strip.process(*m, catenae::span<const float>(in), catenae::span<float>(second),
                                        catenae::control<duck, unit::level>(level), catenae::key<duck>(key)));
        EXPECT_TRUE(same_bits(first, second));
        EXPECT_EQ(first[(50 * 2) + 1], catenae_fixtures::swept_clamp(level[50])
                                           * catenae_fixtures::key_sum<float>::of(in[(50 * 2) + 1], key[50], key[49]));
    }


    // @relation(CAT-CONTROL-016, scope=function)
    TEST(key, SteadyHandsAKeyItsPieces) {
        using stage_t              = added<float, 2, 1>;
        constexpr auto config      = stage_t{} | catenae_fixtures::segmented_stage<2, 16>{};
        using config_t             = std::remove_const_t<decltype(config)>;
        using steady_t             = catenae::steady<config_t>;
        const auto         strip   = catenae::gain<float, 2>{1.0f, 0} | steady_t{config};
        const std::size_t  frames  = 200;
        std::vector<float> in      = ramp_input(frames, 2, 0.05f);
        std::vector<float> key     = ramp_input(frames, 1, -0.2f);
        const auto         through = keyed_output<decltype(strip), stage_t>(strip, in, key, {7});
        std::vector<float> alone(frames * 2);
        auto               a = std::make_unique<catenae::memory_of<config_t>>();
        config.reset(a->state);
        const std::size_t written =
            config.process(*a, catenae::span<const float>(in), catenae::span<float>(alone), catenae::key<stage_t>(key));
        // Steady's FIFO delays what the configuration wrote by its priming.
        const std::size_t primed =
            catenae::stage_traits<steady_t>::exact_latency.up - catenae::stage_traits<config_t>::exact_latency.up;
        for (std::size_t f = 0; f + primed < frames && f < written; ++f) {
            ASSERT_EQ(through[(f + primed) * 2], alone[f * 2]) << "frame " << f;
            ASSERT_EQ(through[((f + primed) * 2) + 1], alone[(f * 2) + 1]) << "frame " << f;
        }
    }


    // @relation(CAT-CONTROL-015, scope=function)
    TEST(key, AFlushIsSilenceToAKey) {
        using stage_t                    = added<float, 2, 1>;
        constexpr std::size_t    delayed = 300;
        constexpr auto           strip   = catenae::delay<float, 2, delayed>{} | stage_t{};
        const std::size_t        frames  = 1000;
        const std::vector<float> in      = ramp_input(frames, 2, 0.3f);
        const std::vector<float> key     = ramp_input(frames, 1, 0.6f);
        std::vector<float>       out(frames * 2);
        std::vector<float>       tail(400 * 2);
        auto                     m = std::make_unique<catenae::memory_of<decltype(strip)>>();
        strip.reset(m->state);
        static_cast<void>(
            strip.process(*m, catenae::span<const float>(in), catenae::span<float>(out), catenae::key<stage_t>(key)));
        const std::size_t written = strip.flush(*m, catenae::span<float>(tail));
        ASSERT_GE(written, delayed);
        // The stage's run over the delayed audio and its key, then its run_held over the delay's
        // tail: the key silent, and the chain keeping no zeros for it.
        std::vector<float> d((frames + 400) * 2, 0.0f);
        std::copy(in.begin(), in.end(), d.begin() + (delayed * 2));
        const stage_t      stage{};
        stage_t::state     st{};
        stage_t::workspace ws{};
        std::vector<float> run_out(frames * 2);
        std::vector<float> held_out(written * 2);
        static_cast<void>(stage.run(st, ws, catenae::span<const float>(d.data(), frames * 2),
                                    catenae::span<float>(run_out), catenae::span<const float>(key)));
        static_cast<void>(stage.run_held(st, ws, catenae::span<const float>(d.data() + (frames * 2), written * 2),
                                         catenae::span<float>(held_out)));
        EXPECT_TRUE(same_bits(out, run_out));
        EXPECT_TRUE(same_bits(std::vector<float>(tail.begin(), tail.begin() + static_cast<std::ptrdiff_t>(written * 2)),
                              held_out));
        // The key's last frame comes out once, halved, and then nothing of it.
        EXPECT_EQ(held_out[0], catenae_fixtures::key_sum<float>::of(in[(frames - delayed) * 2], 0.0f, key.back()));
    }


    // @relation(CAT-CONTROL-013, scope=function)
    TEST(key, AKeyOfAnotherLengthIsTheCallersError) {
        using mono_t                = added<float, 2, 1>;
        constexpr auto        strip = catenae::gain<float, 2>{1.0f, 0} | mono_t{};
        auto                  m     = std::make_unique<catenae::memory_of<decltype(strip)>>();
        std::array<float, 16> in{};
        std::array<float, 16> out{};
        std::array<float, 16> key{};
        strip.reset(m->state);
        const auto frames = [&](std::size_t n) { return catenae::span<const float>(in.data(), n * 2); };
        const auto values = [&](std::size_t n) { return catenae::span<const float>(key.data(), n); };
        // A mono key one value short, and one given a value for each of the input's values.
        CATENAE_EXPECT_CHECK(catenae::check::key_length,
                             static_cast<void>(strip.process(*m, frames(8), catenae::span<float>(out),
                                                             catenae::key<mono_t>(values(7)))));
        CATENAE_EXPECT_CHECK(catenae::check::key_length,
                             static_cast<void>(strip.process(*m, frames(8), catenae::span<float>(out),
                                                             catenae::key<mono_t>(values(16)))));
        // The input's frames are checked first, the key next and the output's room after.
        CATENAE_EXPECT_CHECK(
            catenae::check::input_not_whole_frames,
            static_cast<void>(strip.process(*m, catenae::span<const float>(in.data(), 7), catenae::span<float>(out),
                                            catenae::key<mono_t>(values(7)))));
        CATENAE_EXPECT_CHECK(catenae::check::key_length,
                             static_cast<void>(strip.process(*m, frames(8), catenae::span<float>(out.data(), 2),
                                                             catenae::key<mono_t>(values(7)))));
        CATENAE_EXPECT_CHECK(catenae::check::output_too_small,
                             static_cast<void>(strip.process(*m, frames(8), catenae::span<float>(out.data(), 2),
                                                             catenae::key<mono_t>(values(8)))));
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(
            strip.process(*m, frames(8), catenae::span<float>(out), catenae::key<mono_t>(values(8)))));
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(
            strip.process(*m, frames(0), catenae::span<float>(out), catenae::key<mono_t>(values(0)))));
        // A stereo key given one value a frame.
        using stereo_t        = added<float, 2, 2>;
        constexpr auto stereo = catenae::chain(stereo_t{});
        auto           n      = std::make_unique<catenae::memory_of<decltype(stereo)>>();
        stereo.reset(n->state);
        CATENAE_EXPECT_CHECK(catenae::check::key_length,
                             static_cast<void>(stereo.process(*n, frames(8), catenae::span<float>(out),
                                                              catenae::key<stereo_t>(values(8)))));
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(
            stereo.process(*n, frames(8), catenae::span<float>(out), catenae::key<stereo_t>(values(16)))));
    }


    // @relation(CAT-CHAIN-024, scope=function)
    TEST(key, AKeyOverTheOutputIsCaughtAtTheAuditLevel) {
        if constexpr (catenae::detail::k_audit_level) {
            using stage_t = added<float, 1, 1>;
            const auto c  = catenae::chain(stage_t{});
            auto       m  = std::make_unique<catenae::memory_of<decltype(c)>>();
            c.reset(m->state);
            std::array<float, 16> in{};
            std::array<float, 16> out{};
            CATENAE_EXPECT_CHECK(catenae::check::buffers_overlap,
                                 static_cast<void>(c.process(
                                     *m, catenae::span<const float>(in.data(), 8), catenae::span<float>(out.data(), 8),
                                     catenae::key<stage_t>(catenae::span<const float>(out.data() + 4, 8)))));
            CATENAE_EXPECT_NO_CHECK(static_cast<void>(
                c.process(*m, catenae::span<const float>(in.data(), 8), catenae::span<float>(out.data(), 8),
                          catenae::key<stage_t>(catenae::span<const float>(out.data() + 8, 8)))));
        }
    }


    // @relation(CAT-CHAIN-015, CAT-CONTROL-013, scope=function)
    TEST(key, AFixedExtentTakesAFixedKey) {
        using stage_t               = added<float, 1, 2>;
        constexpr auto        strip = catenae::gain<float, 1>{1.0f, 0} | stage_t{};
        auto                  m     = std::make_unique<catenae::memory_of<decltype(strip)>>();
        auto                  n     = std::make_unique<catenae::memory_of<decltype(strip)>>();
        std::array<float, 32> in{};
        std::array<float, 64> key{};
        std::array<float, 32> fixed_out{};
        std::vector<float>    spans_out(32);
        for (std::size_t i = 0; i < key.size(); ++i) {
            key[i] = 0.01f * static_cast<float>(i);
        }
        strip.reset(m->state);
        strip.reset(n->state);
        strip.process(*m, in, fixed_out, catenae::key<stage_t>(key));
        static_cast<void>(strip.process(*n, catenae::span<const float>(in), catenae::span<float>(spans_out),
                                        catenae::key<stage_t>(key)));
        EXPECT_EQ(std::memcmp(fixed_out.data(), spans_out.data(), sizeof(fixed_out)), 0);
        EXPECT_EQ(fixed_out[5], catenae_fixtures::key_sum<float>::of(0.0f, key[10], key[8]));
    }


    // @relation(CAT-CHAIN-023, CAT-CONTROL-002, scope=function)
    TEST(key, LatencyBeforeAKeyedStage) {
        constexpr auto strip = catenae::delay<float, 2, 3>{} | added<float, 2, 1>{} | catenae::delay<float, 2, 5>{};
        EXPECT_EQ((strip.latency_before<added<float, 2, 1>>().nominal), 3.0f);
    }


    // The generic harness over a keyed stage: its driver gives a key's every channel its
    // function's value a frame, and its held comparison has the key silent.

    float moving_key(std::size_t i) {
        return 0.4f * std::sin(0.21f * static_cast<float>(i)) + (0.001f * static_cast<float>(i % 5));
    }

    float moving_level(std::size_t i) {
        return 2.0f + 1.5f * std::sin(0.37f * static_cast<float>(i));
    }

    std::int16_t moving_key_q15(std::size_t i) {
        return static_cast<std::int16_t>(std::lround(12000.0 * std::sin(0.21 * static_cast<double>(i))));
    }

    template <typename Stage, typename Signals, typename Rest>
    void every_check_passes(const Stage& stage, const Signals& moving, const Rest& rest) {
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 1000, moving));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage, 2000, moving));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true, 64, moving));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage, 1500, moving));
        EXPECT_TRUE(catenae_test::held_is_run_repeating(stage, moving, rest));
    }


    // @relation(CAT-CONTROL-009, CAT-STAGE-021, scope=function)
    TEST(key_harness, EveryCheckPassesOnAKeyedStage) {
        const auto key    = catenae_test::signals(moving_key);
        const auto silent = catenae_test::signals([](std::size_t) { return 0.0f; });
        every_check_passes(added<float, 1, 1>{}, key, silent);
        every_check_passes(added<float, 2, 1>{}, key, silent);
        every_check_passes(added<float, 2, 2>{}, key, silent);
        every_check_passes(added<catenae::q15, 2, 1>{}, catenae_test::signals(moving_key_q15),
                           catenae_test::signals([](std::size_t) { return std::int16_t{0}; }));
        every_check_passes(ducked<2, 1>{}, catenae_test::signals(moving_key, moving_level),
                           catenae_test::signals([](std::size_t) { return 0.0f; }, [](std::size_t) { return 1.0f; }));
    }


    // @relation(CAT-CONTROL-009, CAT-STAGE-021, scope=function)
    TEST(key_harness, TheHeldFormFindsAKeyHeldAtItsLastFrame) {
        EXPECT_FALSE(catenae_test::held_is_run_repeating(added<float, 2, 1, true>{}, catenae_test::signals(moving_key),
                                                         catenae_test::signals([](std::size_t) { return 0.0f; })));
    }

} // namespace
