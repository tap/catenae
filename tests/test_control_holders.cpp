/// @file test_control_holders.cpp
/// @brief What holds a stage with a control, and an event's way to a stage inside a holder
/// (include/catenae/steady.h, chain.h, named.h; docs/contracts/control.md).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstddef>
#include <cstring>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/agc.h"
#include "catenae/chain.h"
#include "catenae/emit.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/overlay.h"
#include "catenae/oversample.h"
#include "catenae/parallel.h"
#include "catenae/planar_section.h"
#include "catenae/steady.h"
#include "catenae/unit.h"
#include "catenae_fixtures/controlled.h"
#include "catenae_fixtures/stages.h"

namespace {

    using catenae_fixtures::counter;
    using catenae_fixtures::envelope;
    using catenae_fixtures::segmented_stage;
    using catenae_fixtures::swept;
    namespace unit = catenae::unit;

    std::vector<float> ones(std::size_t values) {
        return std::vector<float>(values, 1.0f);
    }


    // @relation(CAT-STEADY-006, CAT-CONTROL-003, scope=function)
    TEST(control_holders, SteadyCarriesAControlToAStageAheadOfItsBlockStage) {
        constexpr auto config = swept<2>{} | segmented_stage<2, 16>{};
        using config_t        = std::remove_const_t<decltype(config)>;
        using steady_t        = catenae::steady<config_t>;
        static_assert(
            std::is_same<catenae::stage_traits<steady_t>::controls, catenae::stage_traits<config_t>::controls>::value,
            "it publishes its configuration's entries");
        const auto         strip  = catenae::gain<float, 2>{1.0f, 0} | steady_t{config};
        const std::size_t  frames = 200;
        std::vector<float> in(frames * 2);
        std::vector<float> level(frames);
        for (std::size_t i = 0; i < in.size(); ++i) {
            in[i] = 0.01f * static_cast<float>(i % 89);
        }
        for (std::size_t i = 0; i < frames; ++i) {
            level[i] = 0.5f + 0.01f * static_cast<float>(i % 37);
        }
        // Through steady, in calls of 7 frames; and the configuration alone, in one call.
        std::vector<float> through(frames * 2);
        auto               m = std::make_unique<catenae::memory_of<decltype(strip)>>();
        strip.reset(m->state);
        for (std::size_t at = 0; at < frames; at += 7) {
            const std::size_t n = std::min<std::size_t>(7, frames - at);
            static_cast<void>(strip.process(
                *m, catenae::span<const float>(in.data() + at * 2, n * 2),
                catenae::span<float>(through.data() + at * 2, n * 2),
                catenae::control<swept<2>, unit::level>(catenae::span<const float>(level.data() + at, n))));
        }
        std::vector<float> alone(frames * 2);
        auto               a = std::make_unique<catenae::memory_of<config_t>>();
        config.reset(a->state);
        const std::size_t written = config.process(*a, catenae::span<const float>(in), catenae::span<float>(alone),
                                                   catenae::control<swept<2>, unit::level>(level));
        // Steady's FIFO delays what the configuration wrote by its priming.
        const std::size_t primed =
            catenae::stage_traits<steady_t>::exact_latency.up - catenae::stage_traits<config_t>::exact_latency.up;
        ASSERT_LE(primed + written, frames + primed);
        for (std::size_t f = 0; f + primed < frames && f < written; ++f) {
            ASSERT_EQ(through[(f + primed) * 2], alone[f * 2]) << "frame " << f;
            ASSERT_EQ(through[(f + primed) * 2 + 1], alone[f * 2 + 1]) << "frame " << f;
        }
        // A flush runs it held.
        std::vector<float> tail(64 * 2);
        EXPECT_GT(strip.flush(*m, catenae::span<float>(tail)), 0u);
        EXPECT_EQ(strip.latency_before<swept<2>>().nominal, 0.0f);
    }


    // The rows of the event convention's table: a stage and its state reached through each holder
    // in turn, the event applied there, and its state then the event's.
    // @relation(CAT-CONTROL-010, scope=function)
    TEST(control_holders, AnEventReachesItsStageThroughEachHolder) {
        using env = envelope<2>;
        {
            const auto strip = catenae::gain<float, 2>{1.0f, 0} | env{};
            auto       m     = std::make_unique<catenae::memory_of<decltype(strip)>>();
            strip.reset(m->state);
            strip.stage<env>().trigger(strip.stage_state<env>(m->state));
            EXPECT_EQ(strip.stage_state<env>(m->state).level, 1.0f) << "a member of the chain";
        }
        {
            // A chain joined by | is flattened; one of its own chunk stays a chain inside.
            constexpr auto inner = catenae::with_chunk<32>(catenae::gain<float, 2>{1.0f, 0} | env{});
            using inner_t        = std::remove_const_t<decltype(inner)>;
            const auto strip     = catenae::gain<float, 2>{1.0f, 0} | inner;
            auto       m         = std::make_unique<catenae::memory_of<decltype(strip)>>();
            strip.reset(m->state);
            auto& inner_state = strip.stage_state<inner_t>(m->state);
            strip.stage<inner_t>().stage<env>().trigger(inner_t::stage_state<env>(inner_state));
            EXPECT_EQ(inner_t::stage_state<env>(inner_state).level, 1.0f) << "inside a chain inside it";
        }
        {
            constexpr auto config = env{} | segmented_stage<2, 16>{};
            using config_t        = std::remove_const_t<decltype(config)>;
            using steady_t        = catenae::steady<config_t>;
            const auto strip      = catenae::gain<float, 2>{1.0f, 0} | steady_t{config};
            auto       m          = std::make_unique<catenae::memory_of<decltype(strip)>>();
            strip.reset(m->state);
            auto& inner_state = strip.stage_state<steady_t>(m->state).inner;
            strip.stage<steady_t>().inner().stage<env>().trigger(config_t::stage_state<env>(inner_state));
            EXPECT_EQ(config_t::stage_state<env>(inner_state).level, 1.0f) << "inside steady";
        }
        {
            using par_t      = catenae::parallel<env, catenae::gain<float, 2>>;
            const auto strip = catenae::chain(par_t{env{}, catenae::gain<float, 2>{1.0f, 0}});
            auto       m     = std::make_unique<catenae::memory_of<decltype(strip)>>();
            strip.reset(m->state);
            auto& arm_state = strip.stage_state<par_t>(m->state).a;
            strip.stage<par_t>().arm<0>().trigger(arm_state);
            EXPECT_EQ(arm_state.level, 1.0f) << "inside parallel";
        }
        {
            using mono_env   = envelope<1>;
            using section_t  = catenae::planar_section<2, mono_env>;
            const auto strip = catenae::chain(section_t{mono_env{}});
            auto       m     = std::make_unique<catenae::memory_of<decltype(strip)>>();
            strip.reset(m->state);
            using mono_t = std::remove_cv_t<std::remove_reference_t<decltype(strip.stage<section_t>().mono())>>;
            for (auto& channel : strip.stage_state<section_t>(m->state).channels) {
                strip.stage<section_t>().mono().stage<mono_env>().trigger(mono_t::stage_state<mono_env>(channel));
            }
            for (auto& channel : strip.stage_state<section_t>(m->state).channels) {
                EXPECT_EQ(mono_t::stage_state<mono_env>(channel).level, 1.0f) << "inside planar_section";
            }
        }
        {
            using over_t     = catenae::oversample<2, env>;
            const auto strip = catenae::gain<float, 2>{1.0f, 0} | over_t{env{}};
            auto       m     = std::make_unique<catenae::memory_of<decltype(strip)>>();
            strip.reset(m->state);
            auto& over_state = strip.stage_state<over_t>(m->state);
            strip.stage<over_t>().inner().trigger(over_t::stage_state<env>(over_state));
            EXPECT_EQ(over_t::stage_state<env>(over_state).level, 1.0f) << "inside oversample";
        }
        {
            using emit_t     = catenae::emit<2, counter<2>>;
            using overlay_t  = catenae::overlay<2, counter<2>>;
            const auto strip = catenae::gain<float, 2>{1.0f, 0} | emit_t{counter<2>{}} | overlay_t{counter<2>{}};
            auto       m     = std::make_unique<catenae::memory_of<decltype(strip)>>();
            strip.reset(m->state);
            strip.stage<emit_t>().generator().jump(strip.stage_state<emit_t>(m->state));
            strip.stage<overlay_t>().generator().jump(strip.stage_state<overlay_t>(m->state));
            EXPECT_EQ(strip.stage_state<emit_t>(m->state).next, 100.0f) << "inside emit: its state is the generator's";
            EXPECT_EQ(strip.stage_state<overlay_t>(m->state).next, 100.0f) << "inside overlay";
        }
        {
            using agc_t     = catenae::agc<float, 2, env>;
            const auto made = agc_t::from_spec(catenae::agc_spec{0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0}, env{});
            ASSERT_TRUE(made.has_value());
            const auto strip = catenae::chain(*made);
            auto       m     = std::make_unique<catenae::memory_of<decltype(strip)>>();
            strip.reset(m->state);
            auto& agc_state = strip.stage_state<agc_t>(m->state);
            strip.stage<agc_t>().weighting().trigger(agc_state.weighting);
            EXPECT_EQ(agc_state.weighting.level, 1.0f) << "agc's weighting";
        }
    }


    /// The frame of the input an event split at `k` first acts on, over `strip`: the first frame
    /// of its output that is not zero, its input all ones and the envelope at rest silent.
    template <typename Strip>
    std::size_t first_frame_acted_on(const Strip& strip, std::size_t k) {
        constexpr std::size_t    frames = 64;
        const std::vector<float> in     = ones(frames * 2);
        std::vector<float>       out(frames * 2);
        auto                     m = std::make_unique<catenae::memory_of<Strip>>();
        strip.reset(m->state);
        const std::size_t before = strip.process(*m, catenae::span<const float>(in.data(), k * 2),
                                                 catenae::span<float>(out.data(), frames * 2));
        catenae::stage<envelope<2>>(strip).trigger(Strip::template stage_state<envelope<2>>(m->state));
        static_cast<void>(strip.process(*m, catenae::span<const float>(in.data() + k * 2, (frames - k) * 2),
                                        catenae::span<float>(out.data() + before * 2, (frames - before) * 2)));
        for (std::size_t f = 0; f < frames; ++f) {
            if (out[f * 2] > 0.0f) {
                return f;
            }
        }
        return frames;
    }


    // @relation(CAT-CONTROL-011, scope=function)
    TEST(control_holders, AnEventBehindABlockStageIsEarlyByUpToItsShortfall) {
        // Behind stages of ratio 1 that are frame-synchronous, the event acts at its split.
        constexpr auto synchronous = catenae::gain<float, 2>{1.0f, 0} | envelope<2>{};
        EXPECT_EQ(first_frame_acted_on(synchronous, 20), 20u);
        EXPECT_EQ(first_frame_acted_on(synchronous, 31), 31u);
        // Behind a segmented stage of 16 frames it acts on the start of the burst still held.
        constexpr auto behind = segmented_stage<2, 16>{} | envelope<2>{};
        EXPECT_EQ(first_frame_acted_on(behind, 20), 16u);
        EXPECT_EQ(first_frame_acted_on(behind, 31), 16u);
        EXPECT_EQ(first_frame_acted_on(behind, 32), 32u);
        // Never earlier than the shortfall ahead of it: 15 frames.
        for (std::size_t k = 0; k < 48; ++k) {
            const std::size_t at = first_frame_acted_on(behind, k);
            EXPECT_LE(at, k) << k;
            EXPECT_LE(k - at, 15u) << k;
        }
    }

} // namespace
