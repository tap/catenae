/// @file test_taptools.cpp
/// @brief The trial's battery: TapTools' delay as a catenae stage, through the generic harness
/// and by its own numbers.
//
// Copyright 2026 Timothy Place
//
// That the stage is TapTools' kernel, sample for sample, is compare_with_taptools.cpp's to
// show, where a TapTools checkout is given. These tests need none.

#include <cstddef>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "catenae_test/harness.h"
#include "trial/taptools/delay_line.h"

namespace {

    using namespace catenae_trial;

    // T1: the kernel meets the stage contract as the harness reads it.
    TEST(trial_taptools, TheStagesMeetTheContract) {
        delay_params echo = delay_defaults;
        echo.time_ms      = 10.0;
        echo.feedback     = 0.5;
        echo.mix          = 50.0;
        const delay_line<float, 2, 4800> line{*delay_design<float>::from_spec(echo, 48000.0)};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(line));
        EXPECT_TRUE(catenae_test::counts_are_exact(line));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(line, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(line));
    }

    // T5: the delay is the design's, to the frame, and its longest is the type's.
    TEST(trial_taptools, AnImpulseComesBackAtTheDelay) {
        for (const delay_interp interp : {delay_interp::truncated, delay_interp::hermite}) {
            delay_params p = delay_defaults;
            p.time_ms      = 10.0; // 480 frames at 48 kHz
            p.mix          = 100.0;
            p.interp       = interp;
            using line_t   = delay_line<double, 1, 4800>;
            const line_t line{*delay_design<double>::from_spec(p, 48000.0)};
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
            const line_t long_line{*delay_design<double>::from_spec(p, 48000.0)};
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

} // namespace
