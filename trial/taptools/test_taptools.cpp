/// @file test_taptools.cpp
/// @brief The trial's battery: two of TapTools' kernels as a catenae stage and a generator,
/// through the generic harness and by their own numbers.
//
// Copyright 2026 Timothy Place
//
// That the stages are TapTools' kernels, sample for sample, is compare_with_taptools.cpp's to
// show, where a TapTools checkout is given. These tests need none.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/emit.h"
#include "catenae/gain.h"
#include "catenae_test/harness.h"
#include "trial/taptools/delay_line.h"
#include "trial/taptools/vco.h"

namespace {

    using namespace catenae_trial;

    // T1: every kernel meets the stage contract as the harness reads it.
    TEST(trial_taptools, TheStagesMeetTheContract) {
        delay_params echo = delay_defaults;
        echo.time_ms      = 10.0;
        echo.feedback     = 0.5;
        echo.mix          = 50.0;
        const delay_line<float, 2, 4800> line{*delay_design<float>::make(echo, 48000.0)};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(line));
        EXPECT_TRUE(catenae_test::counts_are_exact(line));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(line, true));
        EXPECT_TRUE(catenae_test::chunking_is_bit_exact(line));
        const vco_driven<float> driven{*vco_design<float>::make(vco_defaults, 48000.0)};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(driven));
        EXPECT_TRUE(catenae_test::counts_are_exact(driven));
        EXPECT_TRUE(catenae_test::chunking_is_bit_exact(driven));
        static_assert(catenae::generator_traits<vco<float>>::opted_in
                          && catenae::stage_traits<vco_driven<float>>::opted_in,
                      "the oscillator is a generator free-running and a stage when it is driven");
        static_assert(sizeof(vco_design<double>) <= catenae::max_configuration_bytes, "a design is a configuration");
    }

    // T5: the delay is the design's, to the frame, and its longest is the type's.
    TEST(trial_taptools, AnImpulseComesBackAtTheDelay) {
        for (const delay_interp interp : {delay_interp::truncated, delay_interp::hermite}) {
            delay_params p = delay_defaults;
            p.time_ms      = 10.0; // 480 frames at 48 kHz
            p.mix          = 100.0;
            p.interp       = interp;
            using line_t   = delay_line<double, 1, 4800>;
            const line_t line{*delay_design<double>::make(p, 48000.0)};
            auto         st = std::make_unique<line_t::state>();
            line.reset(*st);
            catenae::no_workspace ws{};
            std::vector<double>   in(1000, 0.0);
            in[0] = 1.0;
            std::vector<double> out(1000);
            static_cast<void>(line.run(*st, ws, in, out));
            for (std::size_t n = 0; n < out.size(); ++n) {
                ASSERT_EQ(out[n], n == 480 ? 1.0 : 0.0) << n;
            }
            // A time beyond the type's longest is held to it: 4800 frames, whatever is asked.
            p.time_ms = 5000.0;
            const line_t long_line{*delay_design<double>::make(p, 48000.0)};
            line.reset(*st);
            std::vector<double> far_in(6000, 0.0);
            far_in[0] = 1.0;
            std::vector<double> far_out(6000);
            static_cast<void>(long_line.run(*st, ws, far_in, far_out));
            EXPECT_EQ(far_out[4800], 1.0);
        }
        static_assert(sizeof(delay_line<double, 1, 4800>::state) > 4800 * sizeof(double),
                      "the line is in the state: its size is the type's");
    }

    // T6: the oscillator is a generator, so emit puts it at the head of a chain run in place.
    TEST(trial_taptools, TheOscillatorHeadsAChain) {
        constexpr double rate = 48000.0;
        auto             voice =
            catenae::emit{vco<float>{*vco_design<float>::make(vco_defaults, rate)}} | catenae::gain<float, 1>{0.5f, 0};
        using voice_t = decltype(voice);
        auto memory   = std::make_unique<catenae::memory_of<voice_t>>();
        voice.reset(memory->state);
        std::vector<float> out(48000, 7.0f);
        std::size_t        done = 0;
        // A host's vectors of any size, the chain run over the buffer it fills.
        for (const std::size_t n : {std::size_t{64}, std::size_t{1}, std::size_t{511}, std::size_t{47424}}) {
            EXPECT_EQ(voice.process(*memory, catenae::span<const float>(out.data() + done, n),
                                    catenae::span<float>(out.data() + done, n)),
                      n);
            done += n;
        }
        ASSERT_EQ(done, out.size());
        // A saw at 220 Hz: it rises through zero 220 times in a second, within one, and the gain's
        // half is its height.
        std::size_t rises = 0;
        float       peak  = 0.0f;
        for (std::size_t n = 1; n < out.size(); ++n) {
            rises += out[n - 1] < 0.0f && out[n] >= 0.0f ? 1u : 0u;
            peak = std::max(peak, std::fabs(out[n]));
        }
        EXPECT_NEAR(static_cast<double>(rises), 220.0, 1.0);
        EXPECT_GT(peak, 0.45f);
        EXPECT_LT(peak, 0.56f);
    }

} // namespace
