/// @file test_feedback_example.cpp
/// @brief The feedback example's tables (examples/feedback_tables.h): each is what from_spec()
/// makes of the spec beside it.
//
// Copyright 2026 Timothy Place
//
// The tables were printed on the hosted Linux leg (GCC 13, glibc) in hexadecimal; another leg's
// maths library may round a designer's exp, log or pow otherwise, so a real number is held within a
// float ulp of from_spec()'s and a count or a switch exactly.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "feedback_tables.h"

namespace {

    /// Whether b is within a float ulp of a.
    bool within_an_ulp(float a, float b) {
        return b >= std::nextafter(a, -std::numeric_limits<float>::infinity())
               && b <= std::nextafter(a, std::numeric_limits<float>::infinity());
    }

    /// A design's numbers as its reals and its counts and switches.
    struct listed {
        std::vector<float>         reals;
        std::vector<std::uint32_t> counts;
    };

    listed list(const catenae::canceller_numbers<float>& n) {
        return {{n.transition, n.noise_smoothing, n.initial_uncertainty, n.uncertainty_decay, n.regularization,
                 n.transient_floor, n.novelty_smoothing, n.novelty_floor, n.narrowband_guard, n.converge_ratio,
                 n.activity_ratio, n.rescue_drop_ratio, n.shadow_transition, n.shadow_ratio},
                {n.narrowband_hold, n.adapt ? 1u : 0u, n.constrained ? 1u : 0u, n.converge_hold, n.rescue_hold,
                 n.rescue_cooldown, n.shadow_hold}};
    }

    listed list(const catenae::prewhitening_numbers<float>& n) {
        return {{n.ridge, n.largest_gain, n.voicing, n.warping}, {n.order, n.window, n.shortest_lag, n.longest_lag}};
    }

    listed list(const catenae::howl_guard_numbers<float>& n) {
        return {{n.d_threshold, n.a_threshold, n.restart, n.arming_db, n.duck_db, n.strike_db, n.cap_db, n.attribution,
                 n.shadow_smoothing, n.soundcheck_d_margin_db, n.soundcheck_a_margin_db},
                {n.trip_ticks, n.release_ticks, n.quiet_ticks, n.timeout_ticks, n.rearm_ticks, n.probation_ticks,
                 n.decay_ticks, n.window_ticks, n.soundcheck_ticks, n.attack_frames, n.release_frames, n.max_strikes,
                 n.capped ? 1u : 0u, n.lost_in_probation_strikes ? 1u : 0u}};
    }

    listed list(const catenae::howl_detector_numbers<float>& n) {
        return {{n.rate, n.low_octaves, n.high_octaves, n.q, n.attack, n.release, n.loop_frames, n.growth_db_per_pass,
                 n.growth_per_hop, n.prominence, n.linearity, n.rise_db, n.ceiling, n.level, n.level_prominence,
                 n.program_step, n.confidence_attack, n.confidence_release},
                {n.hop, n.slots, n.level_catch ? 1u : 0u, n.hold_hops}};
    }

    /// The table's numbers against from_spec()'s.
    void expect_table(const listed& table, const listed& made, const char* name) {
        ASSERT_EQ(table.reals.size(), made.reals.size()) << name;
        for (std::size_t i = 0; i < table.reals.size(); ++i) {
            EXPECT_TRUE(within_an_ulp(made.reals[i], table.reals[i]))
                << name << " real " << i << ": " << made.reals[i] << " and the table's " << table.reals[i];
        }
        EXPECT_EQ(table.counts, made.counts) << name;
    }

    /// The canceller of hop `Hop` and guard `G` on the warped predictor: the warped numbers' spec, its
    /// transient floor at 4 as the example's.
    template <std::size_t Hop, typename G>
    using warped_canceller =
        catenae::canceller<float, 1, 1, Hop, Hop == 64 ? 16 : 8, catenae::kalman, example::warped, G>;

    // @relation(CAT-CANCELLER-DESIGN-010, CAT-CANCELLER-DESIGN-012, scope=function)
    TEST(feedback_example, TheExampleCancellerTablesAreWhatFromSpecGives) {
        const auto d64  = example::feedback_canceller::design_type::from_spec(example::feedback_spec);
        const auto d256 = example::feedback_canceller_256::design_type::from_spec(example::feedback_256_spec);
        const auto w64  = warped_canceller<64, example::guard_64>::design_type::from_spec(
            warped_canceller<64, example::guard_64>::spec_type::feedback(example::feedback_rate, 64)
                .with_transient_floor(4.0f));
        const auto w256 = warped_canceller<256, example::guard_256>::design_type::from_spec(
            warped_canceller<256, example::guard_256>::spec_type::feedback(example::feedback_rate, 256)
                .with_transient_floor(4.0f));
        ASSERT_TRUE(d64.has_value() && d256.has_value() && w64.has_value() && w256.has_value());
        expect_table(list(example::core_numbers), list(d64->numbers()), "core at 64");
        expect_table(list(example::core_numbers), list(d256->numbers()), "core at 256");
        expect_table(list(example::core_numbers), list(w64->numbers()), "core at 64, warped");
        expect_table(list(example::speech_numbers), list(d64->prewhitening()), "speech at 64");
        expect_table(list(example::speech_numbers), list(d256->prewhitening()), "speech at 256");
        expect_table(list(example::warped_numbers), list(w64->prewhitening()), "warped at 64");
        expect_table(list(example::warped_numbers), list(w256->prewhitening()), "warped at 256");
        // The constant design is the tables'.
        expect_table(list(example::core_numbers), list(example::feedback_design.numbers()), "the design at 64");
    }


    // @relation(CAT-CANCELLER-DESIGN-016, CAT-HOWL-GUARD-017, CAT-HOWL-DETECTOR-012, scope=function)
    TEST(feedback_example, TheExampleGuardTablesAreWhatFromSpecGives) {
        const auto d64  = example::feedback_canceller::design_type::from_spec(example::feedback_spec);
        const auto d256 = example::feedback_canceller_256::design_type::from_spec(example::feedback_256_spec);
        ASSERT_TRUE(d64.has_value() && d256.has_value());
        expect_table(list(example::guard_64_numbers), list(d64->guard().numbers()), "guard at 64");
        expect_table(list(example::guard_256_numbers), list(d256->guard().numbers()), "guard at 256");
        expect_table(list(example::detector_64_numbers), list(d64->guard().detector().design().numbers()),
                     "detector at 64");
        expect_table(list(example::detector_256_numbers), list(d256->guard().detector().design().numbers()),
                     "detector at 256");
        // The constant design's guard is the table's.
        expect_table(list(example::guard_256_numbers), list(example::feedback_256_design.guard().numbers()),
                     "the design's guard at 256");
    }

} // namespace
