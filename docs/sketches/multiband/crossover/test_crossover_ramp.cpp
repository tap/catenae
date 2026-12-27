// Copyright 2026 Timothy Place

/// @file test_crossover_ramp.cpp
/// @brief The moving form against the static one, bit for bit: at rest, after a jump, at every frame
/// of a ramp against a static crossover of that frame's words, which the test works out itself,
/// after the ramp lands, with a third design set while a ramp runs, and in any split into calls.
///
/// Throwaway (docs/sketches/multiband). A line that opens "[ crossover ]" is a number
/// crossover/README.md quotes.

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "crossover_support.h"
#include "sketch/crossover.h"

namespace {

    using crossover_test::count;
    using crossover_test::differing;
    using crossover_test::differing_bytes;
    using crossover_test::layout;
    using crossover_test::name_of;
    using crossover_test::noise_of;
    using crossover_test::rig;
    using crossover_test::spec_of;
    using sketch::crossover_design;
    using sketch::ramped_crossover_design;
    using sketch::redesign;

    /// One shape of crossover the oracle runs.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order>
    struct shape {
        using sample                       = S;
        static constexpr std::size_t ch    = Ch;
        static constexpr std::size_t bands = Bands;
        static constexpr std::size_t order = Order;
    };

    template <typename Shape>
    class CrossoverRamp : public ::testing::Test {};
    using shapes =
        ::testing::Types<shape<float, 1, 2, 4>, shape<double, 1, 2, 4>, shape<float, 2, 3, 4>, shape<double, 2, 3, 4>,
                         shape<float, 2, 4, 8>, shape<double, 2, 4, 8>, shape<float, 1, 5, 3>, shape<double, 1, 5, 3>,
                         shape<float, 2, 3, 2>, shape<double, 2, 3, 2>, shape<float, 1, 4, 1>, shape<double, 1, 4, 1>,
                         shape<float, 1, 3, 6>, shape<double, 2, 8, 4>>;
    TYPED_TEST_SUITE(CrossoverRamp, shapes, );

    /// The oracle: both forms of one shape, and the ramp's words worked out here.
    template <typename Shape>
    struct oracle {
        using S                            = typename Shape::sample;
        static constexpr std::size_t ch    = Shape::ch;
        static constexpr std::size_t bands = Shape::bands;
        static constexpr std::size_t order = Shape::order;
        using filter                       = crossover_design<S, bands, order>;
        using moving_design                = ramped_crossover_design<S, bands, order>;
        using gs                           = std::array<S, bands - 1>;
        using moving                       = rig<S, ch, bands, order, redesign::ramps>;
        using fixed                        = rig<S, ch, bands, order, redesign::steps>;

        static moving_design to(const filter& goal, std::uint32_t frames) {
            return moving_design{goal, frames};
        }

        static moving moving_of(const filter& design, std::uint32_t frames) {
            return moving(typename moving::stage_type(to(design, frames)));
        }

        static fixed fixed_of(const filter& design) {
            return fixed(typename fixed::stage_type{design});
        }

        static filter design_of(layout which) {
            const auto made = filter::from_spec(spec_of<S, bands>(which));
            EXPECT_TRUE(made.has_value());
            return *made;
        }

        /// A ramp as the test works it: where it started, where it goes, and how long it takes.
        struct ramp {
            gs            from{};
            gs            goal{};
            gs            step{};
            gs            floor{};
            std::uint32_t length = 0;

            ramp(const gs& now, const gs& to, std::uint32_t frames)
            : from(now)
            , goal(to)
            , length(frames) {
                for (std::size_t s = 0; s + 1 < bands; ++s) {
                    step[s]  = (to[s] - now[s]) / static_cast<S>(frames);
                    floor[s] = now[s] < to[s] ? now[s] : to[s];
                }
            }

            /// The `g` words of its frame i, counted from 0: the goal less the step times the frames
            /// after this one, not below the lower end.
            gs at(std::uint32_t i) const {
                gs out{};
                for (std::size_t s = 0; s + 1 < bands; ++s) {
                    const S word = goal[s] - step[s] * static_cast<S>(length - 1 - i);
                    out[s]       = word < floor[s] ? floor[s] : word;
                }
                return out;
            }
        };

        /// One frame of a static crossover of these `g` words over the memory `st` holds.
        static void frame_of(fixed& reference, const filter& words, const S* in, S* out) {
            reference.stage.set_design(words);
            reference.run(in, 1, out);
        }

        /// A ramp's frames from `first` to `last` on both, each of the static one's a crossover made
        /// from that frame's words; the last frame of the ramp runs the goal's own design. Returns how
        /// many values or bytes of memory differed.
        static std::size_t ramp_frames(moving& mine, fixed& reference, const ramp& r, const filter& goal,
                                       std::uint32_t first, std::uint32_t last, const std::vector<S>& in,
                                       std::size_t& at) {
            std::size_t    wrong = 0;
            std::vector<S> a(bands * ch);
            std::vector<S> b(bands * ch);
            for (std::uint32_t i = first; i < last; ++i, ++at) {
                mine.run(in.data() + at * ch, 1, a.data());
                const filter words = i + 1 == r.length ? goal : filter::from_table(r.at(i), goal.numbers());
                frame_of(reference, words, in.data() + at * ch, b.data());
                wrong += differing(a, b);
                wrong += differing_bytes(mine.st.ic, reference.st.ic);
            }
            return wrong;
        }

        /// `frames` at rest on both.
        static std::size_t rest_frames(moving& mine, fixed& reference, std::size_t frames, const std::vector<S>& in,
                                       std::size_t& at) {
            std::vector<S> a(frames * bands * ch);
            std::vector<S> b(frames * bands * ch);
            mine.run(in.data() + at * ch, frames, a.data());
            reference.run(in.data() + at * ch, frames, b.data());
            at += frames;
            return differing(a, b) + differing_bytes(mine.st.ic, reference.st.ic);
        }
    };

    // At rest the moving form is the static form: every output and all the memory, in calls of any
    // length.
    TYPED_TEST(CrossoverRamp, AtRestItIsTheStaticForm) {
        using o               = oracle<TypeParam>;
        const auto  design    = o::design_of(layout::wide);
        auto        mine      = o::moving_of(design, 64);
        auto        reference = o::fixed_of(design);
        const auto  in        = noise_of<typename o::S>(2000 * o::ch, 11);
        std::size_t at        = 0;
        std::size_t wrong     = 0;
        for (const std::size_t frames :
             {std::size_t{1}, std::size_t{7}, std::size_t{64}, std::size_t{1}, std::size_t{513}, std::size_t{1000}}) {
            wrong += o::rest_frames(mine, reference, frames, in, at);
        }
        EXPECT_EQ(wrong, 0U);
        EXPECT_EQ(mine.st.remaining, 0U);
    }

    // A ramp of 0 frames is a jump: the next frame runs the new words over the memory the old ones
    // left, as the static form's does.
    TYPED_TEST(CrossoverRamp, ALengthOfZeroJumps) {
        using o               = oracle<TypeParam>;
        const auto  a         = o::design_of(layout::wide);
        const auto  b         = o::design_of(layout::third);
        auto        mine      = o::moving_of(a, 0);
        auto        reference = o::fixed_of(a);
        const auto  in        = noise_of<typename o::S>(900 * o::ch, 12);
        std::size_t at        = 0;
        std::size_t wrong     = o::rest_frames(mine, reference, 300, in, at);
        mine.stage.set_design(o::to(b, 0));
        reference.stage.set_design(b);
        wrong += o::rest_frames(mine, reference, 300, in, at);
        EXPECT_EQ(mine.st.remaining, 0U);
        EXPECT_EQ(differing(mine.st.goal.data(), b.g().data(), o::bands - 1), 0U);
        // And back, from a moving form that holds a ramp's length: the length alone decides.
        mine.stage.set_design(o::to(a, 0));
        reference.stage.set_design(a);
        wrong += o::rest_frames(mine, reference, 300, in, at);
        EXPECT_EQ(wrong, 0U);
    }

    // Every frame of a ramp is the static crossover of that frame's words, and after its last frame
    // the stage is the static crossover of the goal: outputs and memory.
    TYPED_TEST(CrossoverRamp, EveryRampFrameIsAStaticCrossoverOfItsWords) {
        using o                    = oracle<TypeParam>;
        const auto  a              = o::design_of(layout::wide);
        const auto  b              = o::design_of(layout::third);
        std::size_t frames_checked = 0;
        for (const std::uint32_t length : {std::uint32_t{1}, std::uint32_t{2}, std::uint32_t{37}, std::uint32_t{500}}) {
            SCOPED_TRACE(length);
            auto        mine      = o::moving_of(a, length);
            auto        reference = o::fixed_of(a);
            const auto  in        = noise_of<typename o::S>((300 + length) * o::ch, 13 + length);
            std::size_t at        = 0;
            std::size_t wrong     = o::rest_frames(mine, reference, 100, in, at);
            mine.stage.set_design(o::to(b, length));
            const typename o::ramp r(a.g(), b.g(), length);
            wrong += o::ramp_frames(mine, reference, r, b, 0, length, in, at);
            EXPECT_EQ(mine.st.remaining, 0U);
            reference.stage.set_design(b);
            wrong += o::rest_frames(mine, reference, 200, in, at);
            EXPECT_EQ(wrong, 0U);
            frames_checked += length;
        }
        std::printf(
            "[ crossover ] oracle, %s, %lu ch, %lu bands, order %lu: %lu ramp frames, each the static crossover of its words\n",
            name_of<typename o::S>(), count(o::ch), count(o::bands), count(o::order), count(frames_checked));
    }

    // A ramp starts whichever crossover moved: a design that moves one crossover alone, each in turn,
    // ramps it, every frame the static crossover of its words, the others' words the ones they were.
    TYPED_TEST(CrossoverRamp, ARampStartsWhicheverCrossoverMoved) {
        using o                    = oracle<TypeParam>;
        using S                    = typename o::S;
        const auto          spec   = spec_of<S, o::bands>(layout::wide);
        const auto          a      = o::design_of(layout::wide);
        const std::uint32_t length = 40;
        for (std::size_t s = 0; s + 1 < o::bands; ++s) {
            SCOPED_TRACE(s);
            const auto made = o::filter::from_spec(spec.with_frequency(s, spec.frequency[s] * static_cast<S>(1.05)));
            ASSERT_TRUE(made.has_value());
            const auto b   = *made;
            const auto was = a.g();
            const auto now = b.g();
            for (std::size_t other = 0; other + 1 < o::bands; ++other) {
                EXPECT_EQ(differing(&was[other], &now[other], 1) == 0, other != s);
            }
            auto        mine      = o::moving_of(a, length);
            auto        reference = o::fixed_of(a);
            const auto  in        = noise_of<S>((200 + length) * o::ch, 23 + static_cast<std::uint32_t>(s));
            std::size_t at        = 0;
            std::size_t wrong     = o::rest_frames(mine, reference, 100, in, at);
            mine.stage.set_design(o::to(b, length));
            const typename o::ramp r(a.g(), b.g(), length);
            wrong += o::ramp_frames(mine, reference, r, b, 0, 1, in, at);
            EXPECT_EQ(mine.st.remaining, length - 1);
            wrong += o::ramp_frames(mine, reference, r, b, 1, length, in, at);
            EXPECT_EQ(mine.st.remaining, 0U);
            reference.stage.set_design(b);
            wrong += o::rest_frames(mine, reference, 100, in, at);
            EXPECT_EQ(wrong, 0U);
        }
    }

    // A third design set while a ramp runs is ramped to from the words the last frame ran.
    TYPED_TEST(CrossoverRamp, AThirdDesignMidRampStartsFromTheLastFramesWords) {
        using o               = oracle<TypeParam>;
        const auto  a         = o::design_of(layout::wide);
        const auto  b         = o::design_of(layout::third);
        const auto  c         = o::design_of(layout::octave);
        auto        mine      = o::moving_of(a, 0);
        auto        reference = o::fixed_of(a);
        const auto  in        = noise_of<typename o::S>(700 * o::ch, 17);
        std::size_t at        = 0;
        std::size_t wrong     = o::rest_frames(mine, reference, 50, in, at);
        mine.stage.set_design(o::to(b, 200));
        const typename o::ramp first(a.g(), b.g(), 200);
        wrong += o::ramp_frames(mine, reference, first, b, 0, 77, in, at);
        EXPECT_EQ(mine.st.remaining, 123U);
        mine.stage.set_design(o::to(c, 90));
        const typename o::ramp second(first.at(76), c.g(), 90);
        wrong += o::ramp_frames(mine, reference, second, c, 0, 90, in, at);
        EXPECT_EQ(mine.st.remaining, 0U);
        reference.stage.set_design(c);
        wrong += o::rest_frames(mine, reference, 100, in, at);
        // And back to the first while at rest, then a jump in the middle of that ramp.
        mine.stage.set_design(o::to(a, 60));
        const typename o::ramp third(c.g(), a.g(), 60);
        wrong += o::ramp_frames(mine, reference, third, a, 0, 20, in, at);
        mine.stage.set_design(o::to(b, 0));
        reference.stage.set_design(b);
        wrong += o::rest_frames(mine, reference, 100, in, at);
        EXPECT_EQ(mine.st.remaining, 0U);
        EXPECT_EQ(wrong, 0U);
    }

    // A design set and replaced before a frame ran is never ramped from, a call of no frames starts
    // nothing, and a new length alone starts nothing.
    TYPED_TEST(CrossoverRamp, OnlyAFrameStartsARamp) {
        using o               = oracle<TypeParam>;
        const auto  a         = o::design_of(layout::wide);
        const auto  b         = o::design_of(layout::third);
        const auto  c         = o::design_of(layout::octave);
        auto        mine      = o::moving_of(a, 0);
        auto        reference = o::fixed_of(a);
        const auto  in        = noise_of<typename o::S>(400 * o::ch, 19);
        std::size_t at        = 0;
        std::size_t wrong     = o::rest_frames(mine, reference, 50, in, at);
        mine.stage.set_design(o::to(b, 30));
        mine.run(in.data(), 0, nullptr);
        EXPECT_EQ(mine.st.remaining, 0U);
        mine.stage.set_design(o::to(c, 40));
        const typename o::ramp r(a.g(), c.g(), 40);
        wrong += o::ramp_frames(mine, reference, r, c, 0, 40, in, at);
        reference.stage.set_design(c);
        wrong += o::rest_frames(mine, reference, 50, in, at);
        mine.stage.set_design(o::to(c, 5000));
        wrong += o::rest_frames(mine, reference, 50, in, at);
        EXPECT_EQ(mine.st.remaining, 0U);
        EXPECT_EQ(wrong, 0U);
    }

    // A new design is taken over its own length whole, whatever a running ramp had left: a longer one is not
    // cut to it.
    TYPED_TEST(CrossoverRamp, ALongerLengthSetWhileARampRunsIsTakenWhole) {
        using o               = oracle<TypeParam>;
        using S               = typename o::S;
        const auto  a         = o::design_of(layout::wide);
        const auto  b         = o::design_of(layout::third);
        const auto  c         = o::design_of(layout::octave);
        auto        mine      = o::moving_of(a, 0);
        auto        reference = o::fixed_of(a);
        const auto  in        = noise_of<S>(600 * o::ch, 53);
        std::size_t at        = 0;
        std::size_t wrong     = o::rest_frames(mine, reference, 20, in, at);
        mine.stage.set_design(o::to(b, 40));
        const typename o::ramp first(a.g(), b.g(), 40);
        wrong += o::ramp_frames(mine, reference, first, b, 0, 30, in, at);
        EXPECT_EQ(mine.st.remaining, 10U);
        mine.stage.set_design(o::to(c, 300));
        const typename o::ramp second(first.at(29), c.g(), 300);
        wrong += o::ramp_frames(mine, reference, second, c, 0, 1, in, at);
        EXPECT_EQ(mine.st.remaining, 299U);
        wrong += o::ramp_frames(mine, reference, second, c, 1, 300, in, at);
        EXPECT_EQ(mine.st.remaining, 0U);
        reference.stage.set_design(c);
        wrong += o::rest_frames(mine, reference, 50, in, at);
        EXPECT_EQ(wrong, 0U);
    }

    // A reset takes its design's words, so a design set after it and before a frame ran is ramped to from
    // them, as it is after a frame: that one design is the exception to "never ramped from".
    TYPED_TEST(CrossoverRamp, ADesignSetAfterAResetIsRampedTo) {
        using o               = oracle<TypeParam>;
        using S               = typename o::S;
        const auto  a         = o::design_of(layout::wide);
        const auto  b         = o::design_of(layout::third);
        auto        mine      = o::moving_of(a, 0);
        auto        reference = o::fixed_of(a);
        const auto  in        = noise_of<S>(200 * o::ch, 59);
        std::size_t at        = 0;
        mine.stage.set_design(o::to(b, 100));
        const typename o::ramp r(a.g(), b.g(), 100);
        std::size_t            wrong = o::ramp_frames(mine, reference, r, b, 0, 1, in, at);
        EXPECT_EQ(mine.st.remaining, 99U);
        wrong += o::ramp_frames(mine, reference, r, b, 1, 100, in, at);
        // Reset at the new design, it starts there.
        mine.stage.reset(mine.st);
        EXPECT_EQ(differing(mine.st.goal.data(), b.g().data(), o::bands - 1), 0U);
        reference = o::fixed_of(b);
        wrong += o::rest_frames(mine, reference, 50, in, at);
        EXPECT_EQ(mine.st.remaining, 0U);
        EXPECT_EQ(wrong, 0U);
    }

    // A state whose words are not finite: a new design is jumped to, whatever its ramp, since a ramp from
    // such a word would not be finite either.
    TYPED_TEST(CrossoverRamp, AStateThatIsNotFiniteJumps) {
        using o           = oracle<TypeParam>;
        using S           = typename o::S;
        const auto  a     = o::design_of(layout::wide);
        const auto  b     = o::design_of(layout::third);
        std::size_t wrong = 0;
        for (const S bad : {std::numeric_limits<S>::quiet_NaN(), std::numeric_limits<S>::infinity()}) {
            auto        mine      = o::moving_of(a, 0);
            auto        reference = o::fixed_of(a);
            const auto  in        = noise_of<S>(200 * o::ch, 31);
            std::size_t at        = 0;
            wrong += o::rest_frames(mine, reference, 50, in, at);
            mine.st.goal[o::bands - 2] = bad;
            mine.stage.set_design(o::to(b, 100));
            reference.stage.set_design(b);
            wrong += o::rest_frames(mine, reference, 100, in, at);
            EXPECT_EQ(mine.st.remaining, 0U);
            EXPECT_EQ(differing(mine.st.goal.data(), b.g().data(), o::bands - 1), 0U);
        }
        EXPECT_EQ(wrong, 0U);
    }

    // A ramp is the same in any split into calls: a call's end in the middle of a ramp, calls of one
    // frame, and one call over the whole of it.
    TYPED_TEST(CrossoverRamp, ARampIsTheSameInAnySplit) {
        using o                 = oracle<TypeParam>;
        using S                 = typename o::S;
        const auto        a     = o::design_of(layout::wide);
        const auto        b     = o::design_of(layout::third);
        const auto        c     = o::design_of(layout::octave);
        const std::size_t total = 900;
        const auto        in    = noise_of<S>(total * o::ch, 23);
        // The designs change at frames 100 (to b over 300) and 250 (to c over 200), in every split.
        const auto run_split = [&](const std::vector<std::size_t>& cuts, typename o::moving& mine) {
            std::vector<S> out(total * o::bands * o::ch);
            std::size_t    at   = 0;
            std::size_t    next = 0;
            while (at < total) {
                if (at == 100) {
                    mine.stage.set_design(o::to(b, 300));
                }
                if (at == 250) {
                    mine.stage.set_design(o::to(c, 200));
                }
                std::size_t n = cuts[next % cuts.size()];
                ++next;
                const std::size_t until = at < 100 ? 100 : (at < 250 ? 250 : total);
                n                       = n < until - at ? n : until - at;
                mine.run(in.data() + at * o::ch, n, out.data() + at * o::bands * o::ch);
                at += n;
            }
            return out;
        };
        auto       whole     = o::moving_of(a, 0);
        const auto reference = run_split({total}, whole);
        for (const auto& cuts :
             {std::vector<std::size_t>{1}, std::vector<std::size_t>{7, 13, 64}, std::vector<std::size_t>{199, 1, 2}}) {
            auto       mine = o::moving_of(a, 0);
            const auto got  = run_split(cuts, mine);
            EXPECT_EQ(differing(got, reference), 0U);
            // Member by member: a state of doubles has padding after its count, which no copy promises.
            EXPECT_EQ(differing_bytes(mine.st.goal, whole.st.goal) + differing_bytes(mine.st.step, whole.st.step)
                          + differing_bytes(mine.st.floor, whole.st.floor) + differing_bytes(mine.st.ic, whole.st.ic),
                      0U);
            EXPECT_EQ(mine.st.remaining, whole.st.remaining);
        }
    }

    // A length no maker takes can still be written into a design by hand: by `{filter, ramp_frames}` or
    // by `with_ramp_frames()`. The stage holds it to the longest, whose count a `float` has exactly.
    TEST(CrossoverFloor, ALengthPastTheLongestInADesignWrittenByHandRunsAsTheLongest) {
        using design_t      = ramped_crossover_design<float, 2>;
        using moving        = rig<float, 1, 2, 4, redesign::ramps>;
        const std::size_t n = 480;
        const auto        a = design_t::from_spec(sketch::crossover_spec<float, 2>{{0.01F}}, 0);
        const auto        b = design_t::from_spec(sketch::crossover_spec<float, 2>{{0.2F}}, 0);
        ASSERT_TRUE(a.has_value() && b.has_value());
        const auto in   = noise_of<float>(n + 1, 43);
        const auto over = [&](const design_t& to, std::uint32_t& left) {
            moving             mine(moving::stage_type{*a});
            std::vector<float> out(2 * (n + 1));
            mine.run(in.data(), 1, out.data());
            mine.stage.set_design(to);
            mine.run(in.data() + 1, 1, out.data() + 2);
            left = mine.st.remaining;
            mine.run(in.data() + 2, n - 1, out.data() + 4);
            return out;
        };
        const std::uint32_t most = sketch::crossover_max_ramp_frames;
        std::uint32_t       left = 0;
        const auto          held = over(b->with_ramp_frames(most), left);
        EXPECT_EQ(left, most - 1);
        for (const std::uint32_t past : {most + 5, std::uint32_t{0xffffffffU}}) {
            EXPECT_EQ(differing(over(b->with_ramp_frames(past), left), held), 0U) << past;
            EXPECT_EQ(left, most - 1) << past;
            EXPECT_EQ(differing(over(design_t{b->filter, past}, left), held), 0U) << past;
            EXPECT_EQ(left, most - 1) << past;
        }
    }

    // The ramp's floor: a word never falls below the lower end of its ramp. In float a long ramp from
    // a low crossover to a high one has first frames whose word, worked from the goal, is below where
    // it started; the stage runs the start's word there. The case is searched for, so that it is one.
    TEST(CrossoverFloor, ALongRampsFirstWordsAreHeldAtItsLowerEnd) {
        using filter         = crossover_design<float, 2, 4>;
        using moving         = rig<float, 1, 2, 4, redesign::ramps>;
        using fixed          = rig<float, 1, 2, 4, redesign::steps>;
        std::size_t searched = 0;
        std::size_t binding  = 0;
        std::size_t wrong    = 0;
        for (const std::uint32_t length : {std::uint32_t{16251675}, std::uint32_t{15000000}, std::uint32_t{13000000}}) {
            for (const float top : {0.4805f, 0.4627f, 0.44f}) {
                for (int i = 0; i < 400; ++i) {
                    sketch::crossover_spec<float, 2> low{};
                    sketch::crossover_spec<float, 2> high{};
                    low.frequency[0]  = 1.0e-4f * (1.0f + 0.01f * static_cast<float>(i));
                    high.frequency[0] = top;
                    const auto a      = filter::from_spec(low);
                    const auto b      = filter::from_spec(high);
                    ASSERT_TRUE(a.has_value() && b.has_value());
                    ++searched;
                    const float now  = a->g()[0];
                    const float goal = b->g()[0];
                    const float step = (goal - now) / static_cast<float>(length);
                    const float word = goal - step * static_cast<float>(length - 1);
                    if (!(word < now)) {
                        continue;
                    }
                    if (binding == 0) {
                        std::printf(
                            "[ crossover ] floor: a ramp of %lu frames from g %.9g to g %.9g works its first word as "
                            "%.9g, below the start; the stage runs %.9g\n",
                            static_cast<unsigned long>(length), static_cast<double>(now), static_cast<double>(goal),
                            static_cast<double>(word), static_cast<double>(now));
                    }
                    ++binding;
                    moving             mine(moving::stage_type(ramped_crossover_design<float, 2, 4>{*a, 0}));
                    fixed              reference(fixed::stage_type{*a});
                    const auto         in = noise_of<float>(64, 29);
                    std::vector<float> x(2);
                    std::vector<float> y(2);
                    mine.run(in.data(), 1, x.data());
                    reference.run(in.data(), 1, y.data());
                    mine.stage.set_design(ramped_crossover_design<float, 2, 4>{*b, length});
                    for (std::uint32_t n = 1; n < 64; ++n) {
                        const float worked = goal - step * static_cast<float>(length - n);
                        const float held   = worked < now ? now : worked;
                        mine.run(in.data() + n, 1, x.data());
                        reference.stage.set_design(filter::from_table({held}, b->numbers()));
                        reference.run(in.data() + n, 1, y.data());
                        wrong += differing(x, y) + differing_bytes(mine.st.ic, reference.st.ic);
                    }
                }
            }
        }
        std::printf("[ crossover ] floor: of %lu long float ramps searched, the first word of %lu is below its start\n",
                    count(searched), count(binding));
        EXPECT_GT(binding, 0U);
        EXPECT_EQ(wrong, 0U);
    }

    // The same of a crossover that is not the lowest, the lowest standing still: each is held at its own
    // lower end.
    TEST(CrossoverFloor, AnUpperCrossoversFirstWordsAreHeldToo) {
        using filter         = crossover_design<float, 3, 4>;
        using moving         = rig<float, 1, 3, 4, redesign::ramps>;
        using fixed          = rig<float, 1, 3, 4, redesign::steps>;
        std::size_t searched = 0;
        std::size_t binding  = 0;
        std::size_t wrong    = 0;
        for (const std::uint32_t length : {std::uint32_t{16251675}, std::uint32_t{15000000}, std::uint32_t{13000000}}) {
            for (const float top : {0.4805f, 0.4627f, 0.44f}) {
                for (int i = 0; i < 400; ++i) {
                    sketch::crossover_spec<float, 3> low{};
                    sketch::crossover_spec<float, 3> high{};
                    low.frequency  = {1.0e-4f, 1.1e-4f * (1.0f + 0.01f * static_cast<float>(i))};
                    high.frequency = {1.0e-4f, top};
                    const auto a   = filter::from_spec(low);
                    const auto b   = filter::from_spec(high);
                    ASSERT_TRUE(a.has_value() && b.has_value());
                    ++searched;
                    const float now  = a->g()[1];
                    const float goal = b->g()[1];
                    const float step = (goal - now) / static_cast<float>(length);
                    if (!(goal - step * static_cast<float>(length - 1) < now)) {
                        continue;
                    }
                    ++binding;
                    moving             mine(moving::stage_type(ramped_crossover_design<float, 3, 4>{*a, length}));
                    fixed              reference(fixed::stage_type{*a});
                    const auto         in = noise_of<float>(16, 37);
                    std::vector<float> x(3);
                    std::vector<float> y(3);
                    mine.run(in.data(), 1, x.data());
                    reference.run(in.data(), 1, y.data());
                    mine.stage.set_design(ramped_crossover_design<float, 3, 4>{*b, length});
                    for (std::uint32_t n = 1; n < 16; ++n) {
                        const float worked = goal - step * static_cast<float>(length - n);
                        mine.run(in.data() + n, 1, x.data());
                        reference.stage.set_design(
                            filter::from_table({{a->g()[0], worked < now ? now : worked}}, b->numbers()));
                        reference.run(in.data() + n, 1, y.data());
                        wrong += differing(x, y) + differing_bytes(mine.st.ic, reference.st.ic);
                    }
                }
            }
        }
        std::printf(
            "[ crossover ] floor: of %lu long float ramps of an upper crossover searched, the first word of %lu is "
            "below its start\n",
            count(searched), count(binding));
        EXPECT_GT(binding, 0U);
        EXPECT_EQ(wrong, 0U);
    }

} // namespace
