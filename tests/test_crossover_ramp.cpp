/// @file test_crossover_ramp.cpp
/// @brief The crossover's moving form while it moves (include/catenae/crossover.h): every frame of a
/// ramp against the static form run on words worked here from the requirement, where a ramp starts,
/// what replaces it and what does not, its floor, its longest length, any split into calls, and what
/// a memory does in silence however the corners move.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/crossover.h"
#include "catenae/crossover_design.h"
#include "catenae/stage.h"
#include "catenae/svf_design.h"
#include "crossover_support.h"

namespace {

    using catenae::crossover;
    using catenae::crossover_design;
    using catenae::q4_27;
    using catenae::redesign;
    using crossover_support::bits_of;
    using crossover_support::differing;
    using crossover_support::differing_states;
    using crossover_support::emulated;
    using crossover_support::filter_of;
    using crossover_support::name_of;
    using crossover_support::noise;
    using crossover_support::noise_of;
    using crossover_support::rig;
    using crossover_support::shape;
    using crossover_support::sized;
    using crossover_support::spec_of;
    using crossover_support::value_of;

    /// A ramp worked as the requirement words it, apart from the stage: from the `g` the last frame ran
    /// to those of `goal`, over `length` frames.
    template <typename Filter>
    struct worked_ramp {
        using gs_type = decltype(std::declval<const Filter&>().g());
        using value   = typename gs_type::value_type;

        gs_type       from;
        Filter        goal;
        std::uint32_t length;

        /// Crossover `s`'s `g` in frame `i`, from 0, before it is held at the lesser of the ramp's ends. In
        /// Q4.27 the step has 30 more bits than a word and is rounded toward zero, and what is left to go is
        /// rounded down.
        value unheld(std::size_t s, std::uint32_t i) const {
            if constexpr (std::is_integral<value>::value) {
                constexpr std::int64_t one  = std::int64_t{1} << 30U;
                const std::int64_t     step = (std::int64_t{goal.g()[s]} - from[s]) * one / std::int64_t{length};
                const std::int64_t     left = step * std::int64_t{length - 1 - i};
                const std::int64_t     down = left >= 0 ? left / one : -((one - 1 - left) / one);
                return static_cast<value>(goal.g()[s] - down);
            }
            else {
                const value step = (goal.g()[s] - from[s]) / static_cast<value>(length);
                return goal.g()[s] - step * static_cast<value>(length - 1 - i);
            }
        }

        /// The `g` frame `i` runs.
        gs_type at(std::uint32_t i) const {
            gs_type g{};
            for (std::size_t s = 0; s < g.size(); ++s) {
                g[s] = std::max(unheld(s, i), std::min(from[s], goal.g()[s]));
            }
            return g;
        }

        /// The static form's design of frame `i`: the new design's own from the last frame on.
        Filter filter(std::uint32_t i) const {
            return i + 1 >= length ? goal : Filter::from_table(at(i), goal.numbers());
        }
    };


    /// The moving form beside the static one, a frame at a time over one input: how many bits of their
    /// outputs and memories differ.
    template <typename Shape>
    struct side_by_side {
        using format  = typename Shape::format;
        using sample  = typename Shape::sample;
        using filter  = typename Shape::filter;
        using ramp    = worked_ramp<filter>;
        using gs_type = typename ramp::gs_type;

        rig<typename Shape::ramps> moving;
        rig<typename Shape::steps> still;
        noise                      source{59};

        explicit side_by_side(const filter& at)
        : moving(at)
        , still(at) {}

        /// One frame through each, the static form's design `now`.
        std::size_t frame(const filter& now) {
            std::array<sample, Shape::ch>                in{};
            std::array<sample, Shape::ch * Shape::bands> x{};
            std::array<sample, Shape::ch * Shape::bands> y{};
            for (sample& v : in) {
                v = value_of<format>(0.5 * source.next());
            }
            still.set(now);
            moving.run(in.data(), 1, x.data());
            still.run(in.data(), 1, y.data());
            return differing(x, y) + differing(moving.st.ic, still.st.ic);
        }

        std::size_t rest(const filter& at, std::size_t frames) {
            std::size_t wrong = 0;
            for (std::size_t i = 0; i < frames; ++i) {
                wrong += frame(at);
            }
            return wrong;
        }

        /// The first `frames` frames of a ramp, whose count the state is held to.
        std::size_t run(const ramp& r, std::uint32_t frames) {
            std::size_t wrong = 0;
            for (std::uint32_t i = 0; i < frames; ++i) {
                wrong += frame(r.filter(i));
                EXPECT_EQ(moving.st.remaining, i + 1 < r.length ? r.length - 1 - i : 0U) << "frame " << i;
            }
            return wrong;
        }
    };

    /// `Shape`'s design with its lowest corner at `lowest` hertz and each next one `apart` times it.
    template <typename Shape>
    typename Shape::filter corners(double lowest, double apart) {
        std::vector<double> hertz(Shape::splits);
        double              at = lowest;
        for (double& hz : hertz) {
            hz = at;
            at *= apart;
        }
        return filter_of<typename Shape::format, Shape::bands, Shape::order>(
            spec_of<typename Shape::format, Shape::bands>(hertz));
    }

    /// `design` with the corner of crossover `split` alone `times` what it was.
    template <typename Filter>
    Filter with_one_moved(const Filter& design, std::size_t split, double times) {
        auto g   = design.g();
        g[split] = static_cast<typename decltype(g)::value_type>(static_cast<double>(g[split]) * times);
        return Filter::from_table(g, design.numbers());
    }

    /// The next word under a `g`.
    template <typename W>
    W next_below(W g) {
        if constexpr (std::is_integral<W>::value) {
            return g - 1;
        }
        else {
            return std::nextafter(g, W{0});
        }
    }

    template <typename Shape>
    class crossover_ramp : public ::testing::Test {};

    // Every order and format, a mono and a stereo stage; a board has code memory for fewer.
#if defined(CATENAE_TEST_EMULATED)
    using floating = ::testing::Types<shape<float, 1, 2, 4>, shape<double, 1, 3, 4>, shape<float, 2, 4, 8>>;
    using shapes =
        ::testing::Types<shape<float, 1, 2, 4>, shape<double, 1, 3, 4>, shape<float, 2, 4, 8>, shape<q4_27, 1, 3, 4>>;
#else
    using floating = ::testing::Types<shape<float, 1, 2, 4>, shape<double, 1, 2, 4>, shape<float, 2, 3, 4>,
                                      shape<double, 2, 8, 4>, shape<float, 2, 4, 8>, shape<double, 1, 5, 8>>;
    using shapes =
        ::testing::Types<shape<float, 1, 2, 4>, shape<double, 1, 2, 4>, shape<float, 2, 3, 4>, shape<double, 2, 8, 4>,
                         shape<float, 2, 4, 8>, shape<double, 1, 5, 8>, shape<q4_27, 1, 3, 4>, shape<q4_27, 2, 4, 8>>;
#endif
    TYPED_TEST_SUITE(crossover_ramp, shapes, );

    template <typename Shape>
    class crossover_ramp_floating : public ::testing::Test {};
    TYPED_TEST_SUITE(crossover_ramp_floating, floating, );

    template <typename S>
    class crossover_ramp_silence : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(crossover_ramp_silence, formats, );

    // Three moves at each length, up, down and with the corners drawn together so that some rise and
    // others fall, the frames after a ramp's last among them.
    // @relation(CAT-CROSSOVER-015, CAT-CROSSOVER-016, CAT-CROSSOVER-017, scope=function)
    TYPED_TEST(crossover_ramp, EveryFrameIsTheStaticFormOfItsWords) {
        using tried       = TypeParam;
        using ramp        = typename side_by_side<tried>::ramp;
        const auto low    = corners<tried>(70.0, 1.9);
        const auto high   = corners<tried>(2100.0, 1.4);
        const auto middle = corners<tried>(900.0, 1.1);
        for (const std::uint32_t length : {1U, 2U, 37U, 500U}) {
            side_by_side<tried> both(low);
            std::size_t         wrong = both.rest(low, 40);
            auto                at    = low;
            for (const auto& goal : {high, middle, low}) {
                both.moving.set(goal, length);
                wrong += both.run(ramp{at.g(), goal, length}, length);
                EXPECT_EQ(differing(both.moving.st.goal, goal.g()), 0U);
                wrong += both.rest(goal, 60);
                EXPECT_EQ(both.moving.st.remaining, 0U);
                at = goal;
            }
            EXPECT_EQ(wrong, 0U) << "a ramp of " << length << " frames";
        }
    }

    // One crossover alone moves, each in turn, and by a last bit of its `g`; the others stand still.
    // @relation(CAT-CROSSOVER-018, scope=function)
    TYPED_TEST(crossover_ramp, StartsWhicheverCrossoverMoved) {
        using tried   = TypeParam;
        using ramp    = typename side_by_side<tried>::ramp;
        const auto at = corners<tried>(150.0, 1.9);
        for (std::size_t split = 0; split < tried::splits; ++split) {
            side_by_side<tried> both(at);
            std::size_t         wrong = both.rest(at, 20);
            const auto          moved = with_one_moved(at, split, 1.7);
            both.moving.set(moved, 50);
            wrong += both.run(ramp{at.g(), moved, 50}, 50);
            wrong += both.rest(moved, 10);

            auto g            = moved.g();
            g[split]          = next_below(g[split]);
            const auto nudged = tried::filter::from_table(g, moved.numbers());
            both.moving.set(nudged, 9);
            wrong += both.run(ramp{moved.g(), nudged, 9}, 9);
            EXPECT_EQ(wrong, 0U) << "crossover " << split;
        }
    }

    // A call of no frames, whose buffers may be null, leaves either form as it was.
    // @relation(CAT-CROSSOVER-002, scope=function)
    TYPED_TEST(crossover_ramp, ACallOfNoFramesOverNoBuffersDoesNothing) {
        using tried     = TypeParam;
        const auto at   = corners<tried>(150.0, 1.9);
        const auto over = [](auto mine) {
            using stage = decltype(mine.stage);
            mine.run(noise_of<typename tried::format>(20 * tried::ch, 5));
            const typename stage::state before = mine.st;
            catenae::no_workspace       ws{};
            EXPECT_EQ(mine.stage.run(mine.st, ws, {}, {}), 0U);
            return differing_states<stage>(mine.st, before);
        };
        EXPECT_EQ(over(rig<typename tried::ramps>(at)), 0U);
        EXPECT_EQ(over(rig<typename tried::steps>(at)), 0U);
    }

    // A design set and replaced before a frame ran, with calls of no frames between, against one that
    // never saw it; and a call of no frames over a design that waits, and inside a ramp.
    // @relation(CAT-CROSSOVER-018, scope=function)
    TYPED_TEST(crossover_ramp, StartsOnlyWhereAFrameRuns) {
        using tried    = TypeParam;
        using sample   = typename tried::sample;
        using stage    = typename tried::ramps;
        const auto at  = corners<tried>(150.0, 1.9);
        const auto far = corners<tried>(3000.0, 1.25);
        const auto to  = corners<tried>(400.0, 1.5);
        rig<stage> told(at);
        rig<stage> plain(at);
        const auto in = noise_of<typename tried::format>(120 * tried::ch, 61);
        const auto a  = told.run(in);
        const auto b  = plain.run(in);
        EXPECT_EQ(differing(a, b), 0U);

        const auto no_frames = [&told] {
            const typename stage::state before = told.st;
            sample                      untouched{7};
            catenae::no_workspace       ws{};
            EXPECT_EQ(told.stage.run(told.st, ws, {}, catenae::span<sample>(&untouched, 0)), 0U);
            EXPECT_EQ(differing_states<stage>(told.st, before), 0U);
            EXPECT_EQ(bits_of(untouched), bits_of(sample{7}));
        };
        told.set(far, 0);
        no_frames();
        told.set(far, 300);
        no_frames();
        told.set(to, 200);
        no_frames();
        plain.set(to, 200);
        EXPECT_EQ(differing(told.run(in), plain.run(in)), 0U);
        EXPECT_EQ(told.st.remaining, 80U);
        no_frames();
        // Back to where a ramp is going before a frame ran: nothing starts.
        told.set(far, 50);
        no_frames();
        told.set(to, 200);
        EXPECT_EQ(differing(told.run(in), plain.run(in)), 0U);
        EXPECT_EQ(differing_states<stage>(told.st, plain.st), 0U);
        EXPECT_EQ(told.st.remaining, 0U);
    }

    // A ramp of 300 frames replaced after 100: by a shorter one, by one longer than the 200 left, and by
    // a jump; the new design moves the lowest crossover alone, and the others start again from where they
    // are.
    // @relation(CAT-CROSSOVER-019, scope=function)
    TYPED_TEST(crossover_ramp, AReplacedRampStartsFromTheWordsLastRun) {
        using tried        = TypeParam;
        using ramp         = typename side_by_side<tried>::ramp;
        const auto at      = corners<tried>(150.0, 1.9);
        const auto first   = corners<tried>(900.0, 1.4);
        const auto another = with_one_moved(first, 0, 0.31);
        for (const std::uint32_t length : {60U, 200U, 450U, 1U, 0U}) {
            side_by_side<tried> both(at);
            std::size_t         wrong = both.rest(at, 20);
            const ramp          running{at.g(), first, 300};
            both.moving.set(first, 300);
            wrong += both.run(running, 100);
            both.moving.set(another, length);
            if (length > 0) {
                wrong += both.run(ramp{running.at(99), another, length}, length);
            }
            wrong += both.rest(another, 30);
            EXPECT_EQ(both.moving.st.remaining, 0U);
            EXPECT_EQ(wrong, 0U) << "replaced by a ramp of " << length << " frames";
        }
    }

    // At rest and inside a ramp, a length shorter, longer and of 0 with the `g` as they are.
    // @relation(CAT-CROSSOVER-020, scope=function)
    TYPED_TEST(crossover_ramp, ALengthAloneStartsNothing) {
        using tried    = TypeParam;
        using stage    = typename tried::ramps;
        const auto at  = corners<tried>(150.0, 1.9);
        const auto to  = corners<tried>(700.0, 1.5);
        const auto in  = noise_of<typename tried::format>(60 * tried::ch, 67);
        const auto one = [&](std::uint32_t length) {
            rig<stage>  told(at);
            rig<stage>  plain(at);
            std::size_t wrong = differing(told.run(in), plain.run(in));
            told.set(at, length);
            wrong += differing(told.run(in), plain.run(in));
            wrong += differing_states<stage>(told.st, plain.st);
            EXPECT_EQ(told.st.remaining, 0U);
            told.set(to, 200);
            plain.set(to, 200);
            wrong += differing(told.run(in), plain.run(in));
            told.set(to, length);
            EXPECT_EQ(told.stage.design().ramp_frames, length);
            wrong += differing(told.run(in), plain.run(in));
            wrong += differing_states<stage>(told.st, plain.st);
            EXPECT_EQ(told.st.remaining, 80U);
            wrong += differing(told.run(in), plain.run(in));
            wrong += differing(told.run(in), plain.run(in));
            EXPECT_EQ(told.st.remaining, 0U);
            EXPECT_EQ(wrong, 0U) << "a length of " << length;
        };
        one(0);
        one(7);
        one(100000);
    }

    // A jump from rest, over a memory that sounds.
    // @relation(CAT-CROSSOVER-021, scope=function)
    TYPED_TEST(crossover_ramp, ALengthOfNothingIsTheStaticFormsStep) {
        using tried = TypeParam;
        side_by_side<tried> both(corners<tried>(150.0, 1.9));
        std::size_t         wrong = both.rest(corners<tried>(150.0, 1.9), 40);
        for (const double lowest : {2500.0, 60.0, 61.0}) {
            const auto goal = corners<tried>(lowest, 1.3);
            both.moving.set(goal, 0);
            wrong += both.rest(goal, 1);
            EXPECT_EQ(both.moving.st.remaining, 0U);
            wrong += both.rest(goal, 40);
        }
        EXPECT_EQ(wrong, 0U);
    }

    // Each crossover's goal in turn written over, at rest and with a ramp running, and a running ramp's
    // step, under a design that would ramp over 300 frames; a NaN or a minus infinity under a running ramp
    // is held at its floor, and ramped from there.
    // @relation(CAT-CROSSOVER-022, scope=function)
    TYPED_TEST(crossover_ramp_floating, AWordThatIsNotFiniteIsLeftByAJump) {
        using tried          = TypeParam;
        using sample         = typename tried::sample;
        using ramp           = typename side_by_side<tried>::ramp;
        const auto   at      = corners<tried>(150.0, 1.9);
        const auto   to      = corners<tried>(900.0, 1.4);
        const sample never[] = {std::numeric_limits<sample>::quiet_NaN(), std::numeric_limits<sample>::infinity(),
                                -std::numeric_limits<sample>::infinity()};
        for (const bool running : {false, true}) {
            for (const sample bad : never) {
                for (std::size_t split = 0; split < tried::splits; ++split) {
                    const bool          is_held = running && !(bad > sample{0});
                    side_by_side<tried> both(at);
                    std::size_t         wrong = both.rest(at, 20);
                    if (running) {
                        both.moving.set(to, 300);
                        wrong += both.run(ramp{at.g(), to, 300}, 50);
                    }
                    both.moving.st.goal[split] = bad;
                    const auto& goal           = running ? at : to;
                    both.moving.set(goal, 300);
                    if (is_held) {
                        catenae::no_workspace                             none{};
                        const std::array<sample, tried::ch>               in{};
                        std::array<sample, tried::ch*(tried::splits + 1)> out{};
                        both.moving.stage.run(both.moving.st, none, in, out);
                        EXPECT_EQ(both.moving.st.remaining, 299U);
                        EXPECT_EQ(differing(both.moving.st.goal, goal.g()), 0U);
                        continue;
                    }
                    wrong += both.rest(goal, 1);
                    EXPECT_EQ(both.moving.st.remaining, 0U);
                    wrong += both.rest(goal, 20);
                    EXPECT_EQ(differing(both.moving.st.goal, goal.g()), 0U);
                    EXPECT_EQ(wrong, 0U) << static_cast<double>(bad) << " in crossover " << split;
                }
            }
        }
        // And a running ramp's step written over, its goal finite: a NaN gives a NaN and a plus infinity a minus
        // infinity, which the floor holds; a minus infinity gives a plus infinity.
        for (const sample bad : never) {
            for (std::size_t split = 0; split < tried::splits; ++split) {
                side_by_side<tried> both(at);
                std::size_t         wrong = both.rest(at, 20);
                both.moving.set(to, 300);
                wrong += both.run(ramp{at.g(), to, 300}, 50);
                both.moving.st.step[split] = bad;
                both.moving.set(at, 300);
                catenae::no_workspace                             none{};
                const std::array<sample, tried::ch>               in{};
                std::array<sample, tried::ch*(tried::splits + 1)> out{};
                both.moving.stage.run(both.moving.st, none, in, out);
                EXPECT_EQ(both.moving.st.remaining, bad < sample{0} ? 0U : 299U)
                    << static_cast<double>(bad) << " in crossover " << split;
                EXPECT_EQ(differing(both.moving.st.goal, at.g()), 0U);
                EXPECT_EQ(wrong, 0U);
            }
        }
    }

    // The next frame of one long ramp of a stage whose corners stand at `from`, against the oracle's; and
    // whether that frame's `g` of crossover `split` rounded to one under its start.
    template <typename Shape>
    bool first_frame_is_held(const typename Shape::filter& from, const typename Shape::filter& to, std::uint32_t length,
                             std::size_t split, std::size_t& wrong) {
        using both_forms = side_by_side<Shape>;
        const typename both_forms::ramp r{from.g(), to, length};
        const bool                      held = r.unheld(split, 0) < from.g()[split];
        if (held) {
            both_forms both(from);
            wrong += both.rest(from, 1);
            both.moving.set(to, length);
            wrong += both.run(r, 4);
        }
        return held;
    }

    // The document's own ramp, from the words it names, and those words.
    // @relation(CAT-CROSSOVER-023, scope=function)
    TEST(CrossoverFloor, AFirstWordUnderItsStartIsTheStart) {
        using two                           = shape<float, 1, 2, 4>;
        constexpr float                low  = 0.000351858384F;
        constexpr std::uint32_t        most = 16251675;
        const auto                     from = two::filter::from_table({low}, {});
        const auto                     to   = two::filter::from_table({16.3031673F}, {});
        const worked_ramp<two::filter> r{from.g(), to, most};
        EXPECT_EQ(bits_of(r.unheld(0, 0)), bits_of(0.000350952148F));
        EXPECT_EQ(bits_of(r.at(0)[0]), bits_of(low));
        std::size_t wrong = 0;
        EXPECT_TRUE(first_frame_is_held<two>(from, to, most, 0, wrong));
        EXPECT_EQ(wrong, 0U);
    }

    // Two crossovers of one ramp, the document's lowest and another above it, each held at its own start:
    // one below the other's would not do for it.
    // @relation(CAT-CROSSOVER-023, scope=function)
    TEST(CrossoverFloor, EachCrossoverIsHeldAtItsOwn) {
        using three           = shape<float, 1, 3, 4>;
        std::size_t both_held = 0;
        std::size_t wrong     = 0;
        const auto  to        = three::filter::from_table({16.3031673F, 16.5F}, {});
        for (int i = 0; i < 200; ++i) {
            const float above = 0.000351858384F * (1.0F + 0.004F * static_cast<float>(i + 1));
            const auto  from  = three::filter::from_table({0.000351858384F, above}, {});
            const bool  low   = first_frame_is_held<three>(from, to, 16251675, 0, wrong);
            const bool  high  = first_frame_is_held<three>(from, to, 16251675, 1, wrong);
            both_held += low && high ? std::size_t{1} : std::size_t{0};
        }
        EXPECT_GT(both_held, 10U);
        EXPECT_EQ(wrong, 0U);
    }

    // The search: three lengths, three goals near the top and 400 starts near the bottom. The count moves
    // by a few with the last bit of a maths library's tangent.
    // @relation(CAT-CROSSOVER-023, scope=function)
    TEST(CrossoverFloor, IsNoRarityAmongLongRamps) {
        using two             = shape<float, 1, 2, 4>;
        std::size_t held      = 0;
        std::size_t wrong     = 0;
        const auto  corner_of = [](float frequency) { return filter_of<float, 2, 4>({{frequency}}); };
        for (int i = 0; i < 400; ++i) {
            const auto from = corner_of(1.0e-4F * (1.0F + 0.01F * static_cast<float>(i)));
            for (const float top : {0.4805F, 0.4627F, 0.44F}) {
                const auto to = corner_of(top);
                for (const std::uint32_t length : {16251675U, 15000000U, 13000000U}) {
                    held += first_frame_is_held<two>(from, to, length, 0, wrong) ? std::size_t{1} : std::size_t{0};
                }
            }
        }
        std::printf("[ crossover ] floor: of 3600 long ramps in float, the first word of %lu is under its start\n",
                    static_cast<unsigned long>(held));
        EXPECT_NEAR(static_cast<double>(held), 605.0, 30.0);
        EXPECT_EQ(wrong, 0U);
    }

    // Written both ways, against a design that holds 2^24, and one of a frame less, which is another ramp.
    // @relation(CAT-CROSSOVER-024, scope=function)
    TYPED_TEST(crossover_ramp, ALongerLengthThanTheLongestIsTheLongest) {
        using tried                  = TypeParam;
        using sample                 = typename tried::sample;
        using stage                  = typename tried::ramps;
        using ramped                 = typename tried::ramped;
        constexpr std::uint32_t most = std::uint32_t{1} << 24U;
        const auto              at   = corners<tried>(150.0, 1.9);
        const auto              to   = corners<tried>(900.0, 1.4);
        const auto              in   = noise_of<typename tried::format>(300 * tried::ch, 71);
        const auto              over = [&](const ramped& design, std::vector<sample>& out) {
            rig<stage> mine(at);
            mine.stage.set_design(design);
            out = mine.run(in);
            return mine.st;
        };
        std::vector<sample> longest;
        const auto          reference = over(ramped(to, most), longest);
        EXPECT_EQ(reference.remaining, most - 300U);
        for (const std::uint32_t length : std::array<std::uint32_t, 3>{most + 1U, most + 5U, 0xFFFFFFFFU}) {
            std::vector<sample> out;
            EXPECT_EQ(differing_states<stage>(over(ramped(to, length), out), reference), 0U) << length;
            EXPECT_EQ(differing(out, longest), 0U) << length;
            EXPECT_EQ(differing_states<stage>(over(ramped(to, 3).with_ramp_frames(length), out), reference), 0U)
                << length;
            EXPECT_EQ(differing(out, longest), 0U) << length;
        }
        std::vector<sample> out;
        EXPECT_EQ(over(ramped(to, most - 1U), out).remaining, most - 301U);
    }

    // Frames at rest, a ramp left after 100 of its 300 frames, the ramp of 120 that replaces it, and rest:
    // the input cut into calls that end before a ramp's first frame, inside it, on its last and past it.
    // The state is compared wherever a design is set, twice inside a ramp.
    // @relation(CAT-CROSSOVER-025, scope=function)
    TYPED_TEST(crossover_ramp, AnySplitIsTheSameBits) {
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
        const part parts[] = {{at, 0, 33}, {first, 300, 100}, {second, 120, 119}, {second, 120, 60}, {at, 40, 90}};
        const std::vector<std::vector<std::size_t>> splits = {{1000}, {1}, {2}, {7, 13, 64}, {40, 80, 1}, {39, 1, 50}};
        std::vector<rig<stage>>                     each(splits.size(), rig<stage>(at));
        std::size_t                                 wrong = 0;
        std::uint32_t                               seed  = 73;
        for (const part& now : parts) {
            const auto          in = noise_of<typename tried::format>(now.frames * tried::ch, ++seed);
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

    /// The most the energy of a first section's memory came to of the frame before's, and the largest value
    /// of any band at the end.
    struct quiet {
        double most = 0.0;
        double left = 0.0;
    };

    /// `Stage` over 20,000 frames of silence, a design drawn over the whole range of corners before every
    /// `every`-th of them and reached over `ramp_frames`, from a memory drawn within `full` full scales.
    template <typename Stage>
    void in_silence(std::size_t every, std::uint32_t ramp_frames, double full, quiet& found) {
        using form            = crossover_support::shape_of<Stage>;
        using sample          = typename form::sample;
        using filter          = typename form::filter;
        constexpr double low  = std::is_same<sample, float>::value ? 3.1416e-4 : 3.1416e-5;
        constexpr double high = 31.8;
        noise            source(83);
        const auto       drawn = [&source] {
            decltype(std::declval<const filter&>().g()) g{};
            for (sample& word : g) {
                word = static_cast<sample>(low * std::pow(high / low, 0.5 * (source.next() + 1.0)));
            }
            std::sort(g.begin(), g.end());
            for (std::size_t s = 1; s < g.size(); ++s) {
                g[s] = std::max(g[s], g[s - 1] * static_cast<sample>(1.0001));
            }
            return filter::from_table(g, {});
        };
        rig<Stage> mine(drawn());
        for (sample& word : mine.st.ic[0]) {
            word = static_cast<sample>(full * source.next());
        }
        const auto energy = [&mine] {
            const double a = static_cast<double>(mine.st.ic[0][0]);
            const double b = static_cast<double>(mine.st.ic[0][1]);
            return a * a + b * b;
        };
        std::array<sample, form::bands> out{};
        const sample                    nothing = sample{0};
        double                          before  = energy();
        for (std::size_t n = 0; n < 20000; ++n) {
            if (n % every == 0) {
                mine.set(drawn(), ramp_frames);
            }
            mine.run(&nothing, 1, out.data());
            const double now = energy();
            if (before > 1.0e-30) {
                found.most = std::max(found.most, now / before);
            }
            before = now;
        }
        for (const sample v : out) {
            found.left = std::max(found.left, std::fabs(static_cast<double>(v)));
        }
    }

    // Both forms at both orders: the static one's corners new every frame, and the moving one's too, or
    // new every seventh over ramps of 100, which none of them ends.
    // @relation(CAT-CROSSOVER-029, scope=function)
    TYPED_TEST(crossover_ramp_silence, NothingRisesHoweverTheCornersMove) {
        using sample = TypeParam;
        quiet found;
        in_silence<crossover<sample, 1, 2, 4, redesign::steps>>(1, 0, 1.0, found);
        in_silence<crossover<sample, 1, 4, 8, redesign::steps>>(1, 0, 1000.0, found);
        in_silence<crossover<sample, 1, 2, 4, redesign::ramps>>(7, 100, 1000.0, found);
        in_silence<crossover<sample, 1, 4, 8, redesign::ramps>>(7, 100, 1.0, found);
        in_silence<crossover<sample, 1, 2, 4, redesign::ramps>>(1, 0, 1.0, found);
        std::printf(
            "[ crossover ] silence, %s: the first section's energy at most %.17g of the frame before's, and the bands "
            "at most %.2g after 20000 frames\n",
            name_of<sample>(), found.most, found.left);
        EXPECT_LE(found.most, 1.0 + 8.0 * static_cast<double>(std::numeric_limits<sample>::epsilon()));
        EXPECT_GT(found.most, 0.99); // a low corner gives next to none of it up in a frame
        EXPECT_LT(found.left, 1.0e-20);
    }

} // namespace
