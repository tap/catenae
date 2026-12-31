/// @file test_crossover_orders_forms.cpp
/// @brief The crossover's two forms at the orders other than 4 and 8, in `float` and `double`: a ramp's
/// frames, the splits, silence and what is not finite, the latency and the tails, and the stage's bits.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/crossover.h"
#include "catenae/crossover_design.h"
#include "catenae_test/floating_point.h"
#include "crossover_measures.h"
#include "crossover_orders_fingerprints.h"
#include "crossover_orders_shapes.h"
#include "crossover_support.h"

namespace {

    using crossover_orders_shapes::count;
    using crossover_orders_shapes::every_order;
    using crossover_orders_shapes::shapes;
    using crossover_support::after_the_practical_tail;
    using crossover_support::after_the_tail;
    using crossover_support::both_forms_meet_the_contract;
    using crossover_support::corners;
    using crossover_support::crossover;
    using crossover_support::differing;
    using crossover_support::differing_states;
    using crossover_support::drawn;
    using crossover_support::emulated;
    using crossover_support::every_layout;
    using crossover_support::excited;
    using crossover_support::filter_of;
    using crossover_support::hertz_of;
    using crossover_support::in_double;
    using crossover_support::in_silence;
    using crossover_support::latency_is_the_closed_forms;
    using crossover_support::layout;
    using crossover_support::name_of;
    using crossover_support::noise_of;
    using crossover_support::pinned;
    using crossover_support::quiet;
    using crossover_support::redesign;
    using crossover_support::rig;
    using crossover_support::shape;
    using crossover_support::side_by_side;
    using crossover_support::sized;
    using crossover_support::sum_impulse;

    template <typename Shape>
    class crossover_orders_forms : public ::testing::Test {};

    TYPED_TEST_SUITE(crossover_orders_forms, shapes, );

    // --- The two forms ---------------------------------------------------------------------------

    /// The moving form beside the static one from a reset, at rest, over ramps up, down and with the corners
    /// drawn together, and after each: every frame is the static form's of that frame's words.
    template <typename Shape>
    void every_frame_is_the_static_forms(const std::vector<std::uint32_t>& lengths, double apart) {
        using ramp        = typename side_by_side<Shape>::ramp;
        const auto low    = corners<Shape>(70.0, apart);
        const auto high   = corners<Shape>(2100.0, 1.0 + 0.45 * (apart - 1.0));
        const auto middle = corners<Shape>(900.0, 1.1);
        for (const std::uint32_t length : lengths) {
            side_by_side<Shape> both(low);
            std::size_t         wrong = both.rest(low, 40);
            auto                at    = low;
            for (const auto& goal : {high, middle, low}) {
                both.moving.set(goal, length);
                wrong += both.run(ramp{at.g(), goal, length}, length);
                EXPECT_EQ(differing(both.moving.st.goal, goal.g()), 0U);
                wrong += both.rest(goal, 60);
                at = goal;
            }
            EXPECT_EQ(wrong, 0U) << "a ramp of " << length << " frames";
        }
    }

    // @relation(CAT-CROSSOVER-013, CAT-CROSSOVER-015, CAT-CROSSOVER-016, CAT-CROSSOVER-017, scope=function)
    TYPED_TEST(crossover_orders_forms, EveryFrameIsTheStaticFormOfItsWords) {
        every_frame_is_the_static_forms<TypeParam>({1, 2, sized<std::uint32_t>(200, 37)}, 1.9);
    }

#if !defined(CATENAE_TEST_EMULATED) // more bands than a board's code memory has room for
    // Every crossover's words from its own `g`, past the three that four bands have.
    // @relation(CAT-CROSSOVER-015, CAT-CROSSOVER-016, scope=function)
    TEST(crossover_orders_forms_all, ManyBandsAreTheStaticFormsOfTheirWords) {
        every_frame_is_the_static_forms<shape<float, 1, 16, 2>>({2, 37}, 1.3);
        every_frame_is_the_static_forms<shape<float, 1, 16, 3>>({2, 37}, 1.3);
        every_frame_is_the_static_forms<shape<float, 1, 12, 14>>({2, 37}, 1.3);
        every_frame_is_the_static_forms<shape<float, 1, 14, 16>>({2, 37}, 1.3);
        every_frame_is_the_static_forms<shape<double, 1, 10, 5>>({2, 37}, 1.3);
    }
#endif

    // A ramp, one that replaces it, a jump and a ramp a call ends on the last frame of, in splits.
    // @relation(CAT-CROSSOVER-025, scope=function)
    TYPED_TEST(crossover_orders_forms, AnySplitIsTheSameBits) {
        using tried  = TypeParam;
        using sample = typename tried::sample;
        using stage  = typename tried::ramps;
        struct part {
            typename tried::filter goal;
            std::uint32_t          length;
            std::size_t            frames;
        };
        const auto at      = corners<tried>(150.0, 1.9);
        const auto first   = corners<tried>(1100.0, 1.4);
        const auto second  = corners<tried>(300.0, 1.2);
        const part parts[] = {{at, 0, 33}, {first, 300, 100}, {second, 120, 120}, {first, 0, 7}, {at, 40, 90}};
        const std::vector<std::vector<std::size_t>> splits = {{1000}, {1}, {2}, {7, 13, 64}, {40, 80, 1}};
        std::vector<rig<stage>>                     each(splits.size(), rig<stage>(at));
        std::size_t                                 wrong = 0;
        std::uint32_t                               seed  = 107;
        for (const part& now : parts) {
            const auto          in = noise_of<typename tried::format>(now.frames, ++seed);
            std::vector<sample> whole;
            for (std::size_t i = 0; i < splits.size(); ++i) {
                each[i].set(now.goal, now.length);
                const auto out = each[i].run(in, splits[i]);
                if (i == 0) {
                    whole = out;
                }
                wrong += differing(out, whole) + differing_states<stage>(each[i].st, each[0].st);
            }
        }
        EXPECT_EQ(wrong, 0U);
    }

    // @relation(CAT-CROSSOVER-002, scope=function)
    TYPED_TEST(crossover_orders_forms, MeetsTheStageContract) {
        both_forms_meet_the_contract<typename TypeParam::sample, TypeParam::order, 4>();
    }

    // The energy of the first section's memory, of one value at an odd order, with the corners new in every
    // frame or in every seventh.
    // @relation(CAT-CROSSOVER-029, scope=function)
    TYPED_TEST(crossover_orders_forms, NothingRisesInSilence) {
        using sample = typename TypeParam::sample;
        quiet found;
        in_silence<typename TypeParam::steps>(1, 0, 1.0, found);
        in_silence<typename TypeParam::ramps>(7, 100, 1000.0, found);
        EXPECT_LE(found.most, 1.0 + 8.0 * static_cast<double>(std::numeric_limits<sample>::epsilon()));
        EXPECT_GT(found.most, 0.99);
        EXPECT_LT(found.left, 1.0e-20);
    }

    /// `Stage` given one value that is not finite: every band is not a number or infinite from that frame on,
    /// at rest and through a new design, until a reset.
    template <typename Stage>
    void stays_until_a_reset(typename rig<Stage>::sample bad) {
        using sample                = typename rig<Stage>::sample;
        constexpr std::size_t bands = rig<Stage>::bands;
        using filter                = typename rig<Stage>::filter;
        const auto design           = [](layout which) {
            return filter_of<sample, bands, crossover_support::shape_of<Stage>::order>(which);
        };
        const filter        first = design(layout::wide);
        rig<Stage>          mine(first);
        std::vector<sample> in     = noise_of<sample>(200, 89);
        const auto          finite = [](const std::vector<sample>& out) {
            return std::count_if(out.begin(), out.end(), [](sample v) { return std::isfinite(v); });
        };
        in[50]         = bad;
        const auto out = mine.run(in);
        EXPECT_EQ(finite(out), static_cast<std::ptrdiff_t>(50 * bands)) << "the frames before it alone";
        in[50] = sample{0};
        mine.set(design(layout::third), 100);
        EXPECT_EQ(finite(mine.run(in)), 0) << "nor does a design clear it";
        mine.reset();
        EXPECT_EQ(finite(mine.run(in)), static_cast<std::ptrdiff_t>(200 * bands));
    }

    // @relation(CAT-CROSSOVER-047, scope=function)
    TYPED_TEST(crossover_orders_forms, AnInputThatIsNotFiniteStays) {
        using limits = std::numeric_limits<typename TypeParam::sample>;
        stays_until_a_reset<typename TypeParam::steps>(limits::quiet_NaN());
        stays_until_a_reset<typename TypeParam::ramps>(limits::quiet_NaN());
        stays_until_a_reset<typename TypeParam::steps>(limits::infinity());
        stays_until_a_reset<typename TypeParam::ramps>(-limits::infinity());
    }

    // --- The latency and the tails ---------------------------------------------------------------

    // @relation(CAT-CROSSOVER-DESIGN-018, CAT-CROSSOVER-DESIGN-019, scope=function)
    TYPED_TEST(crossover_orders_forms, TheLatencyIsTheSumsDelay) {
        using sample                = typename TypeParam::sample;
        constexpr std::size_t order = TypeParam::order;
        for (const layout which : every_layout) {
            latency_is_the_closed_forms<sample, order, 4>(hertz_of(which, 4));
        }
        crossover_support::noise source(113);
        for (int i = 0; i < sized(50, 4); ++i) {
            latency_is_the_closed_forms<sample, order, 2>(drawn(source, 1));
            latency_is_the_closed_forms<sample, order, 4>(drawn(source, 3));
        }
        // And against what the stage does: the delay at DC of the bands' sum of its own impulse response.
        const auto   design = filter_of<sample, 4, order>(layout::third);
        const auto   h      = sum_impulse(in_double(design), 2 * design.practical_tail_frames());
        const double at_dc  = crossover_support::delay_of(h, 0.0);
        EXPECT_NEAR(static_cast<double>(design.latency().nominal), at_dc, 1e-5 * at_dc + 1e-9);
    }

    // @relation(CAT-CROSSOVER-DESIGN-020, scope=function)
    TYPED_TEST(crossover_orders_forms, AfterTheExactTailEveryBandIsWithinTheResidue) {
        for (const bool on : {true, false}) {
            if (catenae::detail::k_audit_level && on != (CATENAE_FLUSH_TO_ZERO != 0)) {
                continue; // a call at the audit level checks that the thread is as the build states
            }
            const catenae_test::flush_to_zero_scope scope(on);
            double                                  worst   = 0.0;
            std::size_t                             longest = 0;
            for (const excited how : {excited::by_a_square, excited::by_its_memory}) {
                worst = std::max(worst, after_the_tail<typename TypeParam::steps>(layout::third, how, longest));
                if constexpr (!emulated && std::is_same<typename TypeParam::sample, float>::value) {
                    worst = std::max(worst, after_the_tail<typename TypeParam::ramps>(layout::wide, how, longest));
                }
            }
            std::printf("[ crossover orders ] order %lu, %s: %.3g of the residue left after %lu frames\n",
                        count(TypeParam::order), name_of<typename TypeParam::sample>(), worst, count(longest));
            EXPECT_LE(worst, 1.0) << "over the residue, flush-to-zero " << on;
        }
    }

    // @relation(CAT-CROSSOVER-DESIGN-021, scope=function)
    TYPED_TEST(crossover_orders_forms, FromThePracticalTailOnNoBandIsAbove120DecibelsDown) {
        using sample = typename TypeParam::sample;
        double worst = after_the_practical_tail<sample, 4, TypeParam::order>(layout::third);
        if constexpr (!emulated) {
            worst = std::max(worst, after_the_practical_tail<sample, 4, TypeParam::order>(layout::wide));
            worst = std::max(worst, after_the_practical_tail<sample, 2, TypeParam::order>(layout::wide));
        }
        EXPECT_LE(worst, 1e-6);
    }

    // --- The pins --------------------------------------------------------------------------------

    /// Four bands of one order in both forms and both formats, printed and held to its row.
    template <std::size_t Order>
    void holds_its_pins() {
        namespace pins             = catenae_test::crossover_orders_fingerprints;
        const std::uint64_t got[4] = {
            pinned<float, 1, 4, Order, redesign::steps>(), pinned<double, 1, 4, Order, redesign::steps>(),
            pinned<float, 1, 4, Order, redesign::ramps>(), pinned<double, 1, 4, Order, redesign::ramps>()};
        std::printf("[ pin crossover orders ] {%lu, 0x%016llxull, 0x%016llxull, 0x%016llxull, 0x%016llxull},\n",
                    count(Order), static_cast<unsigned long long>(got[0]), static_cast<unsigned long long>(got[1]),
                    static_cast<unsigned long long>(got[2]), static_cast<unsigned long long>(got[3]));
        const auto* const row = std::find_if(std::begin(pins::rows), std::end(pins::rows),
                                             [](const pins::row& r) { return r.order == Order; });
        ASSERT_NE(row, std::end(pins::rows)) << "order " << Order << " has no pin";
        EXPECT_EQ(got[0], row->steps_f32) << "order " << Order << ", steps in float";
        EXPECT_EQ(got[1], row->steps_f64) << "order " << Order << ", steps in double";
        EXPECT_EQ(got[2], row->ramps_f32) << "order " << Order << ", ramps in float";
        EXPECT_EQ(got[3], row->ramps_f64) << "order " << Order << ", ramps in double";
    }

    // @relation(CAT-CROSSOVER-011, scope=function)
    TEST(crossover_orders_forms_all, ThePinsHold) {
        const auto held = [](auto o) { holds_its_pins<decltype(o)::value>(); };
#if defined(CATENAE_TEST_EMULATED)
        every_order<1, 2, 3, 6, 16>(held);
#else
        every_order<1, 2, 3, 5, 6, 7, 9, 10, 11, 12, 13, 14, 15, 16>(held);
#endif
    }

    /// The numbers four bands of `Order` a third of an octave apart state, printed and held to their row: the
    /// tails to a frame or a part in 1,000, by which one target's maths library may differ from another's.
    template <std::size_t Order>
    void holds_its_numbers() {
        namespace pins    = catenae_test::crossover_orders_fingerprints;
        const auto narrow = filter_of<float, 4, Order>(layout::third);
        const auto wide   = filter_of<double, 4, Order>(layout::third);
        std::printf("[ pin crossover orders numbers ] {%lu, %lu, %lu, %.4gf, %lu, %lu},\n", count(Order),
                    count(narrow.tail_frames()), count(narrow.practical_tail_frames()),
                    static_cast<double>(narrow.flush_residue()), count(wide.tail_frames()),
                    count(wide.practical_tail_frames()));
        const auto* const row = std::find_if(std::begin(pins::stated), std::end(pins::stated),
                                             [](const pins::numbers& r) { return r.order == Order; });
        ASSERT_NE(row, std::end(pins::stated)) << "order " << Order << " has no numbers";
        const auto near = [](double got, double want, double least) {
            EXPECT_NEAR(got, want, std::max(least, 1e-3 * want)) << "order " << Order;
        };
        near(static_cast<double>(narrow.tail_frames()), static_cast<double>(row->tail_f32), 1.0);
        near(static_cast<double>(narrow.practical_tail_frames()), static_cast<double>(row->practical_f32), 1.0);
        near(static_cast<double>(narrow.flush_residue()), static_cast<double>(row->residue_f32), 0.0);
        near(static_cast<double>(wide.tail_frames()), static_cast<double>(row->tail_f64), 1.0);
        near(static_cast<double>(wide.practical_tail_frames()), static_cast<double>(row->practical_f64), 1.0);
    }

    // The tails and the residue are bounds, so one that moved and still held would pass the tests above.
    // @relation(CAT-CROSSOVER-DESIGN-020, CAT-CROSSOVER-DESIGN-021, scope=function)
    TEST(crossover_orders_forms_all, TheNumbersStatedHold) {
        const auto held = [](auto o) { holds_its_numbers<decltype(o)::value>(); };
        every_order<1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16>(held);
    }

} // namespace
