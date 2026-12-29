/// @file test_feedback_delay.cpp
/// @brief The feedback delay's contract: its call, its designer, its line, its reads, its glide,
/// its ramps and mix, its loop stage, its tails, its controlled form, its holders, and TapTools'
/// delay as a model (include/catenae/feedback_delay.h; docs/design/feedback_delay.md).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <tuple>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/dc_blocker.h"
#include "catenae/delay.h"
#include "catenae/feedback_delay.h"
#include "catenae/gain.h"
#include "catenae/mix.h"
#include "catenae/named.h"
#include "catenae/parallel.h"
#include "catenae/steady.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/floating_point.h"
#include "catenae_test/harness.h"
#include "delay_line_support.h"
#include "feedback_delay_support.h"

namespace {

    using catenae::dc_blocker;
    using catenae::delay_read;
    using catenae::feedback_delay;
    using catenae::feedback_delay_control;
    using catenae::feedback_delay_spec;
    using catenae::status;
    using feedback_delay_support::runner;
    using feedback_delay_support::same_bits;

    template <typename S>
    using unity = catenae::gain<S, 1>;

    /// A spec in the order of its members.
    template <typename S>
    feedback_delay_spec<S> spec(std::uint32_t frames, double fraction, std::uint32_t longest, std::uint32_t glide,
                                double feedback, double mix, std::uint32_t ramp) {
        return feedback_delay_spec<S>{
            frames, static_cast<S>(fraction), longest, glide, static_cast<S>(feedback), static_cast<S>(mix), ramp};
    }

    /// A stage of a spec, which the test knows it can make.
    template <typename Stage, typename S>
    Stage made(const feedback_delay_spec<S>& s) {
        const auto d = Stage::design_type::from_spec(s);
        EXPECT_TRUE(d.has_value());
        return Stage(*d);
    }

    /// The design of a spec, which the test knows it can make.
    template <typename Stage, typename S>
    typename Stage::design_type design_of(const feedback_delay_spec<S>& s) {
        const auto d = Stage::design_type::from_spec(s);
        EXPECT_TRUE(d.has_value());
        return *d;
    }

    template <typename Stage, typename S, typename Loop>
    Stage made(const feedback_delay_spec<S>& s, const Loop& loop) {
        const auto d = Stage::design_type::from_spec(s);
        EXPECT_TRUE(d.has_value());
        return Stage(*d, loop);
    }

    /// `frames` values of noise on [-scale, scale).
    template <typename S>
    std::vector<S> noise(std::size_t frames, std::uint32_t seed, double scale = 0.5) {
        std::vector<S> out(frames);
        for (S& v : out) {
            v = static_cast<S>(scale * feedback_delay_support::noise(seed));
        }
        return out;
    }

    /// The whole of `in` through a runner in calls of `call` frames.
    template <typename Stage>
    std::vector<typename Stage::backing_value>
    through(runner<Stage>& r, const std::vector<typename Stage::backing_value>& in, std::size_t ch, std::size_t call) {
        std::vector<typename Stage::backing_value> out(in.size());
        const std::size_t                          frames = in.size() / ch;
        for (std::size_t at = 0; at < frames; at += call) {
            const std::size_t n = std::min(call, frames - at);
            r.run(in.data() + (at * ch), out.data() + (at * ch), n, ch);
        }
        return out;
    }

    template <typename S>
    class feedback_delay_typed : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(feedback_delay_typed, formats, );


    // --- A call -----------------------------------------------------------------------------

    // Each frame reads its line before it is written: an impulse through a loop of unity gain
    // comes back at the time, then at twice it times the feedback, and so on, the repeats exact,
    // the output the read alone at a mix of 1 and the input alone at 0; the least time is a chunk.
    //
    // @relation(CAT-FEEDBACK-DELAY-001, scope=function)
    TYPED_TEST(feedback_delay_typed, EachFrameReadsThenWritesItsInputAndTheLoopsOutputFedBack) {
        using sample = TypeParam;
        using stage  = feedback_delay<sample, 1, delay_read::truncated, unity<sample>, 8>;
        for (const std::uint32_t time : {8u, 9u, 100u}) {
            runner<stage> r(made<stage>(spec<sample>(time, 0.0, 200, 0, 0.5, 1.0, 0), unity<sample>(sample{1}, 0)));
            std::vector<sample> in(1000, sample{0});
            in[3]          = sample{1};
            const auto out = through(r, in, 1, 13);
            for (std::size_t n = 0; n < out.size(); ++n) {
                const std::size_t after = n >= 3 ? n - 3 : 1;
                const bool        echo  = n >= 3 && after % time == 0 && after != 0;
                const double      want  = echo ? std::pow(0.5, static_cast<double>(after / time) - 1.0) : 0.0;
                EXPECT_EQ(static_cast<double>(out[n]), want) << time << " frames, frame " << n;
            }
        }
        // At a mix of 0 the output is the input, bit for bit.
        runner<stage> dry(made<stage>(spec<sample>(50, 0.0, 200, 0, 0.9, 0.0, 0), unity<sample>(sample{1}, 0)));
        const auto    in = noise<sample>(700, 5);
        EXPECT_TRUE(same_bits(through(dry, in, 1, 64), in));
    }


    // --- The designer -------------------------------------------------------------------------

    // @relation(CAT-FEEDBACK-DELAY-002, scope=function)
    TYPED_TEST(feedback_delay_typed, FromSpecRefusesEachSpecItCannotMake) {
        using sample      = TypeParam;
        using hermite     = catenae::feedback_delay_design<sample, delay_read::hermite, 32>;
        using truncated   = catenae::feedback_delay_design<sample, delay_read::truncated, 32>;
        using linear      = catenae::feedback_delay_design<sample, delay_read::linear, 32>;
        const sample nan  = std::numeric_limits<sample>::quiet_NaN();
        const auto   good = spec<sample>(100, 0.25, 1000, 480, 0.5, 0.5, 96);
        ASSERT_TRUE(hermite::from_spec(good).has_value());
        const auto refused = [](const auto& made_design, status why) {
            return !made_design.has_value() && made_design.error() == why;
        };
        // A fraction outside [0, 1), at every read, the truncated one included; a feedback outside
        // (-1, 1); a mix outside [0, 1]; any of them not a number.
        for (const sample f : {static_cast<sample>(-0.0001), sample{1}, nan}) {
            EXPECT_TRUE(refused(hermite::from_spec(feedback_delay_spec<sample>(good).with_fraction(f)),
                                status::invalid_argument));
            EXPECT_TRUE(refused(linear::from_spec(feedback_delay_spec<sample>(good).with_fraction(f)),
                                status::invalid_argument));
            EXPECT_TRUE(refused(truncated::from_spec(feedback_delay_spec<sample>(good).with_fraction(f)),
                                status::invalid_argument));
        }
        for (const sample fb : {sample{-1}, sample{1}, sample{2}, nan}) {
            EXPECT_TRUE(refused(hermite::from_spec(good.with_feedback(fb)), status::invalid_argument));
        }
        for (const sample m : {static_cast<sample>(-0.001), static_cast<sample>(1.001), nan}) {
            EXPECT_TRUE(refused(hermite::from_spec(good.with_mix(m)), status::invalid_argument));
        }
        EXPECT_TRUE(hermite::from_spec(good.with_feedback(static_cast<sample>(-0.99)).with_mix(sample{1})).has_value());
        EXPECT_TRUE(hermite::from_spec(good.with_mix(sample{0})).has_value());
        // A glide or a ramp past 2^24 frames; a longest past the read point's word.
        EXPECT_TRUE(hermite::from_spec(good.with_glide_frames(1u << 24u)).has_value());
        EXPECT_TRUE(refused(hermite::from_spec(good.with_glide_frames((1u << 24u) + 1u)), status::out_of_range));
        EXPECT_TRUE(hermite::from_spec(good.with_ramp_frames(1u << 24u)).has_value());
        EXPECT_TRUE(refused(hermite::from_spec(good.with_ramp_frames((1u << 24u) + 1u)), status::out_of_range));
        EXPECT_TRUE(hermite::from_spec(good.with_longest_frames(0x7FFFFFFDu)).has_value());
        EXPECT_TRUE(refused(hermite::from_spec(good.with_longest_frames(0x7FFFFFFEu)), status::out_of_range));
        EXPECT_TRUE(truncated::from_spec(good.with_longest_frames(0x7FFFFFFFu)).has_value());
        EXPECT_TRUE(refused(truncated::from_spec(good.with_longest_frames(0x80000000u)), status::out_of_range));
        // A time below the least, or past the longest; the longest itself with no fraction alone.
        EXPECT_TRUE(refused(hermite::from_spec(good.with_frames(32)), status::out_of_range));
        EXPECT_TRUE(hermite::from_spec(good.with_frames(33)).has_value());
        EXPECT_TRUE(refused(linear::from_spec(good.with_frames(31)), status::out_of_range));
        EXPECT_TRUE(linear::from_spec(good.with_frames(32)).has_value());
        EXPECT_TRUE(refused(hermite::from_spec(good.with_frames(1001)), status::out_of_range));
        EXPECT_TRUE(refused(hermite::from_spec(good.with_frames(1000)), status::out_of_range)); // fraction 0.25
        EXPECT_TRUE(hermite::from_spec(good.with_frames(1000).with_fraction(sample{0})).has_value());
        // A truncated read drops its fraction, so its longest takes one.
        const auto dropped = truncated::from_spec(good.with_frames(1000));
        ASSERT_TRUE(dropped.has_value());
        EXPECT_EQ(dropped->read().frames, 1000u);
        EXPECT_EQ(static_cast<double>(dropped->read().fraction), 0.0);
        EXPECT_EQ(static_cast<double>(dropped->time()), 1000.0);
    }

    // The least time is a chunk, a chunk and a frame for Hermite; the glide's words are rounded
    // so its poles stay real; the repeats are the count the card states; the gains at rest c(mix)
    // and c(1 - mix).
    //
    // @relation(CAT-FEEDBACK-DELAY-003, scope=function)
    TYPED_TEST(feedback_delay_typed, ItsDesignHoldsItsNumbers) {
        using sample = TypeParam;
        static_assert(catenae::feedback_delay_design<sample, delay_read::truncated, 8>::least_frames == 8u, "a chunk");
        static_assert(catenae::feedback_delay_design<sample, delay_read::linear, 8>::least_frames == 8u, "a chunk");
        static_assert(catenae::feedback_delay_design<sample, delay_read::hermite, 8>::least_frames == 9u,
                      "and a frame");
        static_assert(catenae::feedback_delay_design<sample, delay_read::truncated, 1>::span == 0u, "no span");
        static_assert(catenae::feedback_delay_design<sample, delay_read::linear, 1>::span == 1u, "a frame");
        static_assert(catenae::feedback_delay_design<sample, delay_read::hermite, 1>::span == 2u, "two");
        using design = catenae::feedback_delay_design<sample, delay_read::hermite, 32>;
        for (const std::uint32_t g : {1u, 2u, 5u, 10u, 100u, 480u, 4800u, 65536u, 1u << 20u, 1u << 24u}) {
            const auto d = *design::from_spec(spec<sample>(100, 0.0, 1000, g, 0.0, 0.5, 0));
            // a = 1 - exp(-6.6384/G): the decay 1 - 2a and the pull a^2 within a rounding or two.
            const long double a     = -std::expm1(-6.638352067993813L / static_cast<long double>(g));
            const auto        ulp   = static_cast<long double>(std::numeric_limits<sample>::epsilon());
            const long double decay = static_cast<long double>(d.decay());
            const long double pull  = static_cast<long double>(d.pull());
            EXPECT_LE(std::fabs(decay - (1.0L - (2.0L * a))), 2.0L * ulp) << g;
            EXPECT_LE(std::fabs(pull - (a * a)), (2.0L * a * ulp) + (4.0L * ulp * a * a)) << g;
            // Real poles: (1 - decay)^2 - 4 pull, in long double over the stored words, not below 0
            // beyond long double's own rounding of the square.
            const long double g1 = 1.0L - decay;
            EXPECT_GE((g1 * g1) - (4.0L * pull), -(g1 * g1) * 1e-18L) << g;
        }
        const auto jump = *design::from_spec(spec<sample>(100, 0.0, 1000, 0, 0.0, 0.5, 0));
        EXPECT_EQ(static_cast<double>(jump.decay()), 0.0);
        EXPECT_EQ(static_cast<double>(jump.pull()), 0.0);
        // The repeats: ceil(log(1e-6 (1 - |fb|)) / log |fb|).
        for (const double fb : {0.0, 0.1, 0.5, -0.5, 0.9, -0.9, 0.99, 0.999}) {
            const auto          d = *design::from_spec(spec<sample>(100, 0.0, 1000, 0, fb, 0.5, 0));
            const double        f = std::fabs(static_cast<double>(static_cast<sample>(fb)));
            const std::uint64_t want =
                std::fabs(fb) < 1e-300
                    ? 0u
                    : static_cast<std::uint64_t>(std::ceil(std::log(1e-6 * (1.0 - f)) / std::log(f)));
            EXPECT_EQ(d.repeats(), want) << fb;
            EXPECT_EQ(d.periods(), want + 1u) << fb;
        }
        // The gains at rest, c(0) = 1 and c(1) = 0 exactly.
        const auto all_dry = *design::from_spec(spec<sample>(100, 0.0, 1000, 0, 0.0, 0.0, 0));
        const auto all_wet = *design::from_spec(spec<sample>(100, 0.0, 1000, 0, 0.0, 1.0, 0));
        EXPECT_EQ(static_cast<double>(all_dry.dry()), 1.0);
        EXPECT_EQ(static_cast<double>(all_dry.wet()), 0.0);
        EXPECT_EQ(static_cast<double>(all_wet.dry()), 0.0);
        EXPECT_EQ(static_cast<double>(all_wet.wet()), 1.0);
        const auto half = *design::from_spec(spec<sample>(100, 0.0, 1000, 0, 0.0, 0.5, 0));
        EXPECT_TRUE(same_bits(std::vector<sample>{half.dry()}, std::vector<sample>{half.wet()}));
        EXPECT_NEAR(static_cast<double>(half.dry()), std::sqrt(0.5), 4e-7);
        EXPECT_EQ(static_cast<double>(half.inverse_ramp()), 0.0);
        EXPECT_EQ(static_cast<double>(design::from_spec(spec<sample>(100, 0.0, 1000, 0, 0.0, 0.5, 4))->inverse_ramp()),
                  0.25);
    }


    // --- The line and the stage contract ------------------------------------------------------

    // The backing is the longest time and the read's span, frames of every channel; a reset empties
    // it, rests at the design's time, feedback and mix, and resets the loop stage.
    //
    // @relation(CAT-FEEDBACK-DELAY-004, scope=function)
    TYPED_TEST(feedback_delay_typed, ItsLineIsTheLongestAndTheSpanAndAResetEmptiesIt) {
        using sample = TypeParam;
        EXPECT_EQ((made<feedback_delay<sample, 2>>(spec<sample>(100, 0.0, 1000, 0, 0.0, 0.5, 0)).backing_size()),
                  2004u);
        EXPECT_EQ((made<feedback_delay<sample, 3, delay_read::linear>>(spec<sample>(100, 0.0, 1000, 0, 0.0, 0.5, 0))
                       .backing_size()),
                  3003u);
        EXPECT_EQ((made<feedback_delay<sample, 1, delay_read::truncated>>(spec<sample>(100, 0.0, 1000, 0, 0.0, 0.5, 0))
                       .backing_size()),
                  1000u);
        using stage = feedback_delay<sample, 2>;
        runner<stage> r(made<stage>(spec<sample>(100, 0.5, 1000, 480, 0.7, 0.5, 96)));
        const auto    in    = noise<sample>(2 * 3000, 9);
        const auto    first = through(r, in, 2, 64);
        r.stage.set_design(design_of<stage>(spec<sample>(300, 0.25, 1000, 480, 0.2, 0.9, 96)));
        static_cast<void>(through(r, in, 2, 64));
        // Dirty its line and its loop's state, then reset: the line is zeros and the output is the
        // first design's from its start.
        r.stage.set_design(design_of<stage>(spec<sample>(100, 0.5, 1000, 480, 0.7, 0.5, 96)));
        std::fill(r.line.begin(), r.line.end(), sample{3});
        r.st->loop.y1[0] = sample{5};
        r.reset();
        EXPECT_TRUE(
            std::all_of(r.line.begin(), r.line.end(), [](sample v) { return v <= sample{0} && v >= sample{0}; }));
        EXPECT_EQ(static_cast<double>(r.position()), 100.5);
        EXPECT_TRUE(same_bits(through(r, in, 2, 64), first));
        // The stage of a spec is the stage of its design.
        const auto from = stage::from_spec(spec<sample>(100, 0.5, 1000, 480, 0.7, 0.5, 96));
        ASSERT_TRUE(from.has_value());
        EXPECT_EQ(from->design().read().frames, 100u);
        EXPECT_FALSE(stage::from_spec(spec<sample>(10, 0.5, 1000, 480, 0.7, 0.5, 96)).has_value());
        using looped     = feedback_delay<sample, 1, delay_read::hermite, unity<sample>>;
        const auto other = looped::from_spec(spec<sample>(100, 0.5, 1000, 480, 0.7, 0.5, 96),
                                             unity<sample>(static_cast<sample>(0.5), 0));
        ASSERT_TRUE(other.has_value());
        EXPECT_EQ(static_cast<double>(other->loop().design().level), 0.5);
        static_assert(std::is_trivially_copyable<stage>::value && sizeof(stage) <= 512u, "a configuration");
        static_assert(std::is_trivially_copyable<typename stage::state>::value, "plain storage");
        static_assert(catenae::stage_traits<stage>::has_backing && !catenae::stage_traits<stage>::has_controls,
                      "a backing and no control");
    }

    /// The stage contract under the generic harness.
    template <typename Stage, typename... Signals>
    void every_check_passes(const Stage& stage, const Signals&... signals) {
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 1000, signals...));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage, 2000, signals...));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true, 64, signals...));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage, 1500, signals...));
    }

    struct echo_name {};

    // It meets the stage contract, alone and in three holders that carry a backing, and a holder
    // of a view or a chain is so through its loop stage.
    //
    // @relation(CAT-FEEDBACK-DELAY-004, CAT-STAGE-026, scope=function)
    TEST(feedback_delay_harness, EveryCheckPasses) {
        using stage  = feedback_delay<float, 2>;
        const auto d = made<stage>(spec<float>(70, 0.37, 200, 48, 0.6, 0.5, 16));
        every_check_passes(d);
        every_check_passes(made<feedback_delay<double, 1, delay_read::linear, dc_blocker<double, 1>, 8>>(
            spec<double>(9, 0.5, 10, 0, -0.5, 0.3, 0)));
        every_check_passes(made<feedback_delay<float, 1, delay_read::truncated, unity<float>, 4>>(
            spec<float>(5, 0.0, 33, 7, 0.9, 1.0, 3), unity<float>(0.5f, 0)));
        every_check_passes(catenae::gain<float, 2>(0.5f, 0) | d);
        every_check_passes(catenae::steady<stage>(d));
        every_check_passes(catenae::name<echo_name>(d));
        every_check_passes(catenae::parallel<stage, catenae::gain<float, 1>, catenae::align::by_caller>(
            d, catenae::gain<float, 1>(0.5f, 0)));
        static_assert(!catenae::holds_view<stage>::value && !catenae::is_chain<stage>::value, "its loop's");
        using chained = decltype(catenae::chain(catenae::gain<float, 1>(1.0f, 0)) | dc_blocker<float, 1>{});
        static_assert(catenae::is_chain<feedback_delay<float, 1, delay_read::hermite, chained>>::value, "its loop's");
        static_assert(!catenae::is_size_exempt<stage>::value
                          && catenae::is_size_exempt<feedback_delay<float, 1, delay_read::hermite, chained>>::value,
                      "its loop's");
    }

    // Around a loop past 512 bytes that is no chain, a parallel of two matrices, the delay is past them too and is
    // a stage: each stage in the loop is held to them, and what holds it is not.
    //
    // @relation(CAT-STAGE-007, CAT-FEEDBACK-DELAY-004, scope=function)
    TEST(feedback_delay_harness, FollowsItsLoopInSize) {
        using matrix = catenae::mix<float, 8, 8>;
        using loop   = catenae::parallel<matrix, matrix>;
        using stage  = feedback_delay<float, 16, delay_read::linear, loop>;
        static_assert(sizeof(matrix) <= catenae::max_configuration_bytes
                          && sizeof(stage) > catenae::max_configuration_bytes,
                      "past a stage's size, and each stage it holds not");
        static_assert(catenae::is_size_exempt<stage>::value && !catenae::is_chain<stage>::value, "its loop's");
        static_assert(catenae::is_size_exempt<
                          feedback_delay<float, 16, delay_read::linear, catenae::steady<catenae::chain<loop>>>>::value,
                      "a steady's, which is its chain's");
        std::array<float, 64> gains{};
        for (std::size_t i = 0; i < gains.size(); ++i) {
            gains[i] = 0.001f * static_cast<float>(i);
        }
        const auto d =
            made<stage>(spec<float>(70, 0.37, 200, 48, 0.6, 0.5, 16), loop{matrix(gains, 0), matrix(gains, 0)});
        EXPECT_TRUE(catenae_test::reset_ignores_storage(d, 300));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(d, 300));
    }


    // --- The reads ----------------------------------------------------------------------------

    /// What a read at `frames` and `fraction` of the input gives on frame n, in long double.
    template <delay_read Read>
    long double read_of(const std::vector<long double>& x, std::size_t n, std::uint32_t frames, long double fraction) {
        const auto at = [&](std::size_t back) { return n >= back ? x[n - back] : 0.0L; };
        if (Read == delay_read::truncated) {
            return at(frames);
        }
        if (Read == delay_read::linear) {
            return ((1.0L - fraction) * at(frames)) + (fraction * at(frames + 1u));
        }
        long double y = 0.0L;
        for (std::size_t j = 0; j < 4; ++j) {
            // back - frames first, a whole number: exact, so no bit of the fraction is lost.
            const std::size_t back = frames + 2u - j;
            y += delay_line_support::keys((2.0L - static_cast<long double>(j)) - fraction) * at(back);
        }
        return y;
    }

    template <typename S, delay_read Read>
    void read_is_its_definition(std::uint32_t frames, double fraction) {
        using stage = feedback_delay<S, 2, Read, dc_blocker<S, 2>, 16>;
        runner<stage>     r(made<stage>(spec<S>(frames, fraction, 400, 0, 0.0, 1.0, 0)));
        const auto        in  = noise<S>(2 * 2000, frames);
        const auto        out = through(r, in, 2, 61);
        const long double f = Read == delay_read::truncated ? 0.0L : static_cast<long double>(static_cast<S>(fraction));
        const double      bound = std::is_same<S, float>::value ? 2e-7 : 4e-16;
        for (std::size_t c = 0; c < 2; ++c) {
            std::vector<long double> x(2000);
            for (std::size_t n = 0; n < 2000; ++n) {
                x[n] = static_cast<long double>(in[(n * 2) + c]);
            }
            double most = 0.0;
            for (std::size_t n = 0; n < 2000; ++n) {
                const long double want = read_of<Read>(x, n, frames, f);
                most =
                    std::max(most, static_cast<double>(std::fabs(want - static_cast<long double>(out[(n * 2) + c]))));
            }
            EXPECT_LE(most, bound) << frames << " + " << fraction;
        }
    }

    // At rest each read is its definition, delay_line's, at the design's time.
    //
    // @relation(CAT-FEEDBACK-DELAY-005, scope=function)
    TYPED_TEST(feedback_delay_typed, EachReadIsItsDefinitionAtRest) {
        using sample = TypeParam;
        for (const double f : {0.0, 0.25, 0.5, 0.8125, 0.999}) {
            read_is_its_definition<sample, delay_read::truncated>(16, f);
            read_is_its_definition<sample, delay_read::linear>(16, f);
            read_is_its_definition<sample, delay_read::hermite>(17, f);
            read_is_its_definition<sample, delay_read::linear>(333, f);
            read_is_its_definition<sample, delay_read::hermite>(398, f);
        }
        read_is_its_definition<sample, delay_read::hermite>(400, 0.0);
        read_is_its_definition<sample, delay_read::linear>(400, 0.0);
    }


    // --- The glide ----------------------------------------------------------------------------

    /// A mono stage over a loop of unity gain, its read point stepped a frame at a time from
    /// `from` to `to` over a glide of `g`: the point after each frame, until 8 frames past its end.
    template <typename S>
    struct glide_path {
        std::vector<long double> points; ///< the read point after each frame
        std::size_t              end;    ///< the frame the glide ended on
        bool                     exact;  ///< whether it ended on its goal's word
    };

    template <typename S>
    glide_path<S> glide_of(std::uint32_t from, std::uint32_t to, std::uint32_t g, std::uint32_t longest = 10000,
                           std::size_t most = 100000000) {
        using stage       = feedback_delay<S, 1, delay_read::hermite, unity<S>>;
        const auto design = [&](std::uint32_t t) { return design_of<stage>(spec<S>(t, 0.0, longest, g, 0.0, 1.0, 0)); };
        runner<stage> r(stage(design(from), unity<S>(S{1}, 0)));
        r.stage.set_design(design(to));
        glide_path<S>  p{{}, 0, false};
        std::vector<S> in(256, S{0}), out(256);
        // A frame a call until it ends, then in calls of 256.
        for (std::size_t n = 0; n < most; ++n) {
            r.run(in.data(), out.data(), 1, 1);
            p.points.push_back(r.position());
            if (r.st->gliding == 0u) {
                p.end   = n;
                p.exact = r.st->position == r.st->goal;
                break;
            }
        }
        return p;
    }

    // A glide comes within 1 % of its jump on frame G + 1 and not before, either way; it ends on
    // its goal's word, its error and speed then under 2^-20 frames; it passes the goal by no more
    // than its steps' rounding; a jump of one frame glides too.
    //
    // @relation(CAT-FEEDBACK-DELAY-006, scope=function)
    TYPED_TEST(feedback_delay_typed, AGlideComesWithinOnePercentOnFrameGlidePlusOne) {
        using sample = TypeParam;
        for (const std::uint32_t g : {5u, 10u, 20u, 50u, 100u, 480u, 4800u}) {
            for (const auto& jump :
                 {std::pair<std::uint32_t, std::uint32_t>{2000u, 3000u}, {3000u, 2000u}, {500u, 501u}, {501u, 500u}}) {
                const auto        p    = glide_of<sample>(jump.first, jump.second, g);
                const long double to   = jump.second;
                const long double size = std::fabs(to - static_cast<long double>(jump.first));
                std::size_t       in   = 0;
                for (std::size_t n = 0; n < p.points.size(); ++n) {
                    if (std::fabs(p.points[n] - to) > 0.01L * size) {
                        in = n + 1;
                    }
                }
                // points[n] is the point after frame n's step, which frame n + 1 reads at: the read
                // within 1 % from frame `in + 1`.
                EXPECT_EQ(in + 1, std::size_t{g} + 1u) << g << ": " << jump.first << " to " << jump.second;
                EXPECT_TRUE(p.exact) << g;
                long double past = 0.0L;
                for (const long double x : p.points) {
                    past = std::max(past, to > jump.first ? x - to : to - x);
                }
                EXPECT_LE(static_cast<double>(past), 1e-6 * static_cast<double>(size)) << g;
            }
        }
    }

    // A glide of 2^24 frames ends, either way.
    //
    // @relation(CAT-FEEDBACK-DELAY-006, scope=function)
    TYPED_TEST(feedback_delay_typed, AGlideOfTwoToThe24FramesEnds) {
        using sample    = TypeParam;
        using stage     = feedback_delay<sample, 1, delay_read::truncated, unity<sample>>;
        const auto make = [](std::uint32_t t) {
            return design_of<stage>(spec<sample>(t, 0.0, 1000, 1u << 24u, 0.0, 1.0, 0));
        };
        for (const auto& jump : {std::pair<std::uint32_t, std::uint32_t>{100u, 900u}, {900u, 100u}}) {
            runner<stage>       r(stage(make(jump.first), unity<sample>(sample{1}, 0)));
            std::vector<sample> in(4096, sample{0}), out(4096);
            r.stage.set_design(make(jump.second));
            std::size_t calls = 0;
            for (; calls < 6u * 4096u && (calls == 0 || r.st->gliding != 0u); ++calls) {
                r.run(in.data(), out.data(), 4096, 1);
            }
            EXPECT_EQ(r.st->gliding, 0u) << jump.first;
            EXPECT_EQ(r.st->position, r.st->goal) << jump.first;
            EXPECT_GT(calls, 4096u) << "past its 2^24 frames";
        }
    }

    // A new time set while a glide runs is glided to from where the read point is, at the speed it
    // has; a glide of 0 jumps on the frame its design is taken, a glide running included.
    //
    // @relation(CAT-FEEDBACK-DELAY-007, scope=function)
    TYPED_TEST(feedback_delay_typed, ANewTimeMidGlideGlidesFromWhereTheReadIs) {
        using sample    = TypeParam;
        using stage     = feedback_delay<sample, 1, delay_read::hermite, unity<sample>>;
        const auto make = [](std::uint32_t t, std::uint32_t g) {
            return design_of<stage>(spec<sample>(t, 0.0, 4000, g, 0.0, 1.0, 0));
        };
        runner<stage> r(stage(make(1000, 400), unity<sample>(sample{1}, 0)));
        sample        in = sample{0}, out = sample{0};
        r.stage.set_design(make(2000, 400));
        for (int n = 0; n < 150; ++n) {
            r.run(&in, &out, 1, 1);
        }
        const long double p     = r.position();
        const sample      speed = r.st->speed;
        EXPECT_GT(p, 1000.0L);
        EXPECT_LT(p, 2000.0L);
        r.stage.set_design(make(1500, 400));
        r.run(&in, &out, 1, 1);
        // The frame after the new time steps by the speed it had: no jump.
        EXPECT_NEAR(static_cast<double>(r.position() - p), static_cast<double>(speed), 1e-6);
        std::size_t frames = 0;
        while (r.st->gliding != 0u && frames < 100000) {
            r.run(&in, &out, 1, 1);
            ++frames;
        }
        EXPECT_EQ(static_cast<double>(r.position()), 1500.0);
        // A glide of 0 set mid-glide, the time unchanged: the read is at the time on its frame.
        r.stage.set_design(make(3000, 400));
        for (int n = 0; n < 100; ++n) {
            r.run(&in, &out, 1, 1);
        }
        EXPECT_EQ(r.st->gliding, 1u);
        r.stage.set_design(make(3000, 0));
        r.run(&in, &out, 1, 1);
        EXPECT_EQ(r.st->gliding, 0u);
        EXPECT_EQ(static_cast<double>(r.position()), 3000.0);
        // And a new time at a glide of 0 jumps on its frame.
        r.stage.set_design(make(1234, 0));
        std::vector<sample> ramp(3000);
        for (std::size_t n = 0; n < ramp.size(); ++n) {
            ramp[n] = static_cast<sample>(n);
        }
        std::vector<sample> got(ramp.size());
        r.run(ramp.data(), got.data(), ramp.size(), 1);
        EXPECT_EQ(static_cast<double>(got[2000]), 2000.0 - 1234.0);
    }

    // A glide does not carry its read point past its range but by a step's rounding: over random
    // new times at one glide, the least and the longest among them, the point stays within a frame
    // of them. A glide's length changed
    // while it runs can carry the point past them, at the speed it has; every frame is still read
    // within them: a line of the frame's own index, read, gives a time inside the range.
    //
    // @relation(CAT-FEEDBACK-DELAY-008, scope=function)
    TYPED_TEST(feedback_delay_typed, TheReadStaysWithinItsRange) {
        using sample                  = TypeParam;
        using stage                   = feedback_delay<sample, 1, delay_read::hermite, unity<sample>>;
        constexpr std::uint32_t least = 33, longest = 9600;
        std::uint32_t           seed = 17u;
        const auto              draw = [&](std::uint32_t n) {
            seed = (seed * 1664525u) + 1013904223u;
            return (seed >> 8) % n;
        };
        const auto time = [&] {
            const std::uint32_t pick = draw(4);
            return pick == 0 ? least : (pick == 1 ? longest : least + draw(longest - least));
        };
#if defined(CATENAE_TEST_EMULATED)
        constexpr int times = 100;
#else
        constexpr int times = 2000;
#endif
        std::vector<sample> in(1, sample{0}), out(1);
        for (const std::uint32_t g : {1u, 5u, 50u, 480u, 4800u}) {
            runner<stage> r(
                made<stage>(spec<sample>(least, 0.0, longest, g, 0.0, 1.0, 0), unity<sample>(sample{1}, 0)));
            long double low = 1e9L, high = 0.0L;
            for (int k = 0; k < times; ++k) {
                const std::uint32_t t = time();
                const double        f = t == longest ? 0.0 : static_cast<double>(draw(1000)) / 1000.0;
                r.stage.set_design(design_of<stage>(spec<sample>(t, f, longest, g, 0.0, 1.0, 0)));
                for (std::uint32_t n = 1u + draw(500); n > 0; --n) {
                    r.run(in.data(), out.data(), 1, 1);
                    low  = std::min(low, r.position());
                    high = std::max(high, r.position());
                }
            }
            // Within a frame: a step's rounding in float, where the read is held.
            EXPECT_GE(low, static_cast<long double>(least) - 1.0L) << g;
            EXPECT_LE(high, static_cast<long double>(longest) + 1.0L) << g;
        }
        // Each design a new glide's length: the point leaves the range, the read does not.
        using exact = feedback_delay<double, 1, delay_read::hermite, unity<double>>;
        runner<exact> r(made<exact>(spec<double>(least, 0.0, longest, 50, 0.0, 1.0, 0), unity<double>(1.0, 0)));
        double        index = 0.0, out_d = 0.0;
        for (; index < 10000.0; index += 1.0) {
            r.run(&index, &out_d, 1, 1);
        }
        long double point_low = 1e9L, point_high = 0.0L;
        double      read_low = 1e9, read_high = 0.0;
        const auto  step = [&] {
            r.run(&index, &out_d, 1, 1);
            point_low  = std::min(point_low, r.position());
            point_high = std::max(point_high, r.position());
            read_low   = std::min(read_low, index - out_d);
            read_high  = std::max(read_high, index - out_d);
            index += 1.0;
        };
        // A glide of one frame to the longest, then the same time over 2000 frames: the speed of the
        // first, some 9,540 frames a frame, is carried into the second, whose pull is small.
        r.stage.set_design(design_of<exact>(spec<double>(longest, 0.0, longest, 1, 0.0, 1.0, 0)));
        step();
        r.stage.set_design(design_of<exact>(spec<double>(longest, 0.0, longest, 2000, 0.0, 1.0, 0)));
        for (int n = 0; n < 8000; ++n) {
            step();
        }
        EXPECT_GT(point_high, static_cast<long double>(longest) + 1000.0L)
            << "a glide's length changed can carry the point";
        for (int k = 0; k < times; ++k) {
            const std::uint32_t t = time();
            r.stage.set_design(design_of<exact>(spec<double>(t, 0.0, longest, 1u + draw(2000), 0.0, 1.0, 0)));
            for (std::uint32_t n = 1u + draw(500); n > 0; --n) {
                step();
            }
        }
        EXPECT_GE(read_low, static_cast<double>(least) - 1e-6);
        EXPECT_LE(read_high, static_cast<double>(longest) + 1e-6);
    }

    // A glide of one frame over 48,000 leaves a speed of thousands of frames a frame. Carried into
    // a glide of 2^20 frames, whose pull is small, it walks the read point to the end of its word,
    // 2^31 frames, in under 80,000 frames. The point is held there and does not wrap, and every
    // frame is still read within the range.
    //
    // @relation(CAT-FEEDBACK-DELAY-008, scope=function)
    TYPED_TEST(feedback_delay_typed, TheReadPointIsHeldToItsWord) {
        using sample                  = TypeParam;
        using stage                   = feedback_delay<sample, 1, delay_read::hermite, unity<sample>>;
        constexpr std::uint32_t least = 33, longest = 48100;
        constexpr std::size_t   call = 64;
        runner<stage> r(made<stage>(spec<sample>(100, 0.0, longest, 1, 0.0, 1.0, 0), unity<sample>(sample{1}, 0)));
        std::vector<sample> in(call), out(call);
        std::size_t         index = 0; // the input is its frame's index, exact in float to 2^24
        long double         low = 1e12L, high = 0.0L;
        double              read_low = 1e12, read_high = 0.0;
        const auto          run = [&](std::size_t frames) {
            for (std::size_t f = 0; f < frames; ++f) {
                in[f] = static_cast<sample>(index + f);
            }
            r.run(in.data(), out.data(), frames, 1);
            for (std::size_t f = 0; f < frames; ++f) {
                const double time = static_cast<double>(index + f) - static_cast<double>(out[f]);
                read_low          = std::min(read_low, time);
                read_high         = std::max(read_high, time);
            }
            index += frames;
            low  = std::min(low, r.position());
            high = std::max(high, r.position());
        };
        for (int n = 0; n < 800; ++n) { // 51,200 frames: the line holds the input past its longest time
            run(call);
        }
        read_low  = 1e12; // from here every read is of the input
        read_high = 0.0;
        r.stage.set_design(design_of<stage>(spec<sample>(longest, 0.0, longest, 1, 0.0, 1.0, 0)));
        run(1);
        r.stage.set_design(design_of<stage>(spec<sample>(48000, 0.0, longest, 1u << 20u, 0.0, 1.0, 0)));
        bool held = false;
        for (int n = 0; n < 1250; ++n) { // 80,000 frames
            run(call);
            held = held || r.st->position == std::numeric_limits<std::int64_t>::max();
        }
        EXPECT_TRUE(held) << "the point reached " << static_cast<double>(high) << " frames";
        EXPECT_EQ(r.st->position, std::numeric_limits<std::int64_t>::max()) << "and stays at the end of its word";
        EXPECT_GE(low, 99.0L) << "the point never wraps";
        // Within a frame in float, whose input passes 2^16 here: Hermite's weights times the index.
        EXPECT_GE(read_low, static_cast<double>(least) - 1.0);
        EXPECT_LE(read_high, static_cast<double>(longest) + 1.0);
    }


    // --- The ramps and the mix ----------------------------------------------------------------

    // A new feedback or mix ramps linearly over the ramp's frames, each frame the goal less the
    // frames left times the step, the goal exact on its last frame; a new one mid-ramp ramps from
    // where the old one was.
    //
    // @relation(CAT-FEEDBACK-DELAY-009, scope=function)
    TYPED_TEST(feedback_delay_typed, TheFeedbackAndTheMixRampToTheirGoals) {
        using sample    = TypeParam;
        using stage     = feedback_delay<sample, 1, delay_read::truncated, unity<sample>>;
        const auto make = [](double fb, double mix, std::uint32_t ramp) {
            return design_of<stage>(spec<sample>(5000, 0.0, 5000, 0, fb, mix, ramp));
        };
        // The line is silent for 5000 frames: the output is the dry gain times a constant 1.
        runner<stage>       r(stage(make(0.0, 0.0, 100), unity<sample>(sample{1}, 0)));
        std::vector<sample> one(400, sample{1}), out(400);
        r.stage.set_design(make(0.0, 1.0, 100));
        r.run(one.data(), out.data(), 400, 1);
        const sample step = sample{1} * r.stage.design().inverse_ramp();
        for (std::size_t n = 0; n < 100; ++n) {
            const sample x    = sample{1} - (static_cast<sample>(99 - n) * step);
            const sample want = catenae::detail::feedback_mix_gain(x);
            EXPECT_EQ(static_cast<double>(out[n]), static_cast<double>(want)) << n;
        }
        EXPECT_EQ(static_cast<double>(out[99]), 0.0); // the goal, c(1), on the last frame
        EXPECT_EQ(static_cast<double>(out[100]), 0.0);
        // Mid-ramp, a new goal: the ramp starts where the mix was.
        runner<stage> m(stage(make(0.0, 0.0, 100), unity<sample>(sample{1}, 0)));
        m.stage.set_design(make(0.0, 1.0, 100));
        m.run(one.data(), out.data(), 40, 1);
        m.stage.set_design(make(0.0, 0.5, 100));
        m.run(one.data(), out.data() + 40, 200, 1);
        const sample now   = sample{1} - (sample{60} * step);
        const sample step2 = (static_cast<sample>(0.5) - now) * m.stage.design().inverse_ramp();
        EXPECT_EQ(static_cast<double>(out[40]), static_cast<double>(catenae::detail::feedback_mix_gain(
                                                    static_cast<sample>(0.5) - (sample{99} * step2))));
        EXPECT_EQ(static_cast<double>(out[139]), static_cast<double>(m.stage.design().dry()));
        // The feedback ramps the same way: an impulse's first repeat comes back at its frame's
        // feedback, through a loop of unity gain, a truncated read and a mix of 1.
        using short_stage  = feedback_delay<sample, 1, delay_read::truncated, unity<sample>, 1>;
        const auto fb_make = [](double fb) {
            return design_of<short_stage>(spec<sample>(10, 0.0, 10, 0, fb, 1.0, 50));
        };
        runner<short_stage> f(short_stage(fb_make(0.0), unity<sample>(sample{1}, 0)));
        f.stage.set_design(fb_make(0.8));
        std::vector<sample> impulse(80, sample{0}), got(80);
        impulse[30] = sample{1};
        f.run(impulse.data(), got.data(), 80, 1);
        const sample fb_step = static_cast<sample>(0.8) * f.stage.design().inverse_ramp();
        // Frame 40 reads the impulse, and writes it back at frame 40's feedback, 9 frames from the
        // ramp's end; frame 50 reads that.
        EXPECT_EQ(static_cast<double>(got[40]), 1.0);
        EXPECT_EQ(static_cast<double>(got[50]), static_cast<double>(static_cast<sample>(0.8) - (sample{9} * fb_step)));
    }

    // c(0) = 1 and c(1) = 0 exactly; the power c(x)^2 + c(1 - x)^2 is 1 within 3.60e-7 in float
    // over every float on [0, 1], and within 6.7e-16 in double; c is the cosine within 1.53e-7 and
    // 2.8e-16, and falls, but once in float by an ulp. double's two are measured against long
    // double, so they are checked where long double is wider than double: where it is double, the
    // reference is libm's cosine in double, a few ulps from the truth itself (3.3e-16 on macOS arm64).
    //
    // @relation(CAT-FEEDBACK-DELAY-010, CAT-FEEDBACK-DELAY-TABLES-001, scope=function)
    TEST(feedback_delay_mix, ItIsAtEqualPowerWithinItsBound) {
        using catenae::detail::feedback_mix_gain;
        EXPECT_EQ(static_cast<double>(feedback_mix_gain(0.0f)), 1.0);
        EXPECT_EQ(static_cast<double>(feedback_mix_gain(1.0f)), 0.0);
        EXPECT_EQ(feedback_mix_gain(0.0), 1.0);
        EXPECT_EQ(feedback_mix_gain(1.0), 0.0);
        constexpr double pi = 3.14159265358979323846;
#if defined(CATENAE_TEST_EMULATED)
        constexpr std::uint32_t stride = 4099u; // a prime: every float the host walks, one in 4099 here
#else
        constexpr std::uint32_t stride = 1u;
#endif
        double power = 0.0, cosine = 0.0;
        float  before = 2.0f;
        int    rises  = 0;
        for (std::uint32_t bits = 0; bits <= 0x3F800000u; bits += stride) {
            float x;
            std::memcpy(&x, &bits, sizeof x);
            const float  c = feedback_mix_gain(x);
            const float  s = feedback_mix_gain(1.0f - x);
            const double pw =
                (static_cast<double>(c) * static_cast<double>(c)) + (static_cast<double>(s) * static_cast<double>(s));
            power  = std::max(power, std::fabs(pw - 1.0));
            cosine = std::max(cosine, std::fabs(static_cast<double>(c) - std::cos(pi * 0.5 * static_cast<double>(x))));
            rises += c > before && stride == 1u ? 1 : 0;
            before = c;
        }
        EXPECT_LE(power, 3.60e-7);
        EXPECT_LE(cosine, 1.53e-7);
        EXPECT_LE(rises, 1); // once, by an ulp, at x = 0.486167
        EXPECT_EQ(static_cast<double>(feedback_mix_gain(0.486166954f))
                      - static_cast<double>(feedback_mix_gain(0.486166924f)),
                  static_cast<double>(std::nextafter(0.722303271f, 1.0f) - 0.722303271f));
        if constexpr (std::numeric_limits<long double>::digits >= 64) {
            std::uint64_t seed    = 5u;
            double        power_d = 0.0, cosine_d = 0.0;
#if defined(CATENAE_TEST_EMULATED)
            constexpr std::uint32_t draws = 1u << 14u;
#else
            constexpr std::uint32_t draws = 1u << 22u;
#endif
            for (std::uint32_t k = 0; k < draws; ++k) {
                seed           = (seed * 6364136223846793005ull) + 1442695040888963407ull;
                const double x = static_cast<double>(seed >> 11u) * (1.0 / 9007199254740992.0);
                const auto   c = static_cast<long double>(feedback_mix_gain(x));
                const auto   s = static_cast<long double>(feedback_mix_gain(1.0 - x));
                power_d        = std::max(power_d, static_cast<double>(std::fabs((c * c) + (s * s) - 1.0L)));
                cosine_d       = std::max(
                    cosine_d, static_cast<double>(std::fabs(
                                  c - std::cos(3.14159265358979323846264L * 0.5L * static_cast<long double>(x)))));
            }
            EXPECT_LE(power_d, 6.7e-16);
            EXPECT_LE(cosine_d, 2.8e-16);
        }
    }


    // c from the rows as written, summed in double for float's and in long double for double's,
    // is the cosine within 6.14e-8 and 6.3e-18 at the generator's 4001 points; double's is checked
    // where long double is wider than double.
    //
    // @relation(CAT-FEEDBACK-DELAY-TABLES-001, scope=function)
    TEST(feedback_delay_tables, TheRowsAreTheCosineWithinTheirBounds) {
        const auto& f32   = catenae::detail::k_mix_quotient_f32;
        const auto& f64   = catenae::detail::k_mix_quotient_f64;
        double      worst = 0.0;
        for (int i = 0; i <= 4000; ++i) {
            const double x = static_cast<double>(i) / 4000.0;
            const double u = x * x;
            double       q = static_cast<double>(f32[f32.size() - 1]);
            for (std::size_t k = f32.size() - 1; k-- > 0;) {
                q = (q * u) + static_cast<double>(f32[k]);
            }
            const double c = (1.0 - u) * ((u * q) + 1.0);
            worst          = std::max(worst, std::fabs(c - std::cos(3.14159265358979323846 * 0.5 * x)));
        }
        EXPECT_LE(worst, 6.14e-8);
        if constexpr (std::numeric_limits<long double>::digits >= 64) {
            long double most = 0.0L;
            for (int i = 0; i <= 4000; ++i) {
                const long double x = static_cast<long double>(i) / 4000.0L;
                const long double u = x * x;
                auto              q = static_cast<long double>(f64[f64.size() - 1]);
                for (std::size_t k = f64.size() - 1; k-- > 0;) {
                    q = (q * u) + static_cast<long double>(f64[k]);
                }
                const long double c = (1.0L - u) * ((u * q) + 1.0L);
                most = std::max(most, std::fabs(c - std::cos(3.141592653589793238462643383279502884L * 0.5L * x)));
            }
            EXPECT_LE(static_cast<double>(most), 6.3e-18 + 1e-18); // and long double's own roundings
        }
    }


    // --- Chunks and splits --------------------------------------------------------------------

    template <std::size_t Chunk>
    std::vector<float> chunked(std::size_t call) {
        using stage = feedback_delay<float, 2, delay_read::hermite, dc_blocker<float, 2>, Chunk>;
        runner<stage>      r(made<stage>(spec<float>(480, 0.37, 960, 0, 0.6, 0.4, 96)));
        const auto         in = noise<float>(2 * 64 * 150, 3);
        std::vector<float> out(in.size());
        std::size_t        at     = 0;
        const std::size_t  frames = in.size() / 2;
        while (at < frames) {
            if (at >= 3000 && at < 3000 + call) {
                r.stage.set_design(design_of<stage>(spec<float>(200, 0.81, 960, 480, 0.8, 0.9, 960)));
            }
            if (at >= 6000 && at < 6000 + call) {
                r.stage.set_design(design_of<stage>(spec<float>(700, 0.11, 960, 240, -0.5, 0.2, 100)));
            }
            const std::size_t n = std::min(call, frames - at);
            r.run(in.data() + (2 * at), out.data() + (2 * at), n, 2);
            at += n;
        }
        return out;
    }

    // The output is the same bits at every chunk the time accepts and under every split, at rest,
    // in a glide and in a ramp.
    //
    // @relation(CAT-FEEDBACK-DELAY-011, scope=function)
    TEST(feedback_delay, ItsOutputIsTheSameAtEveryChunkAndSplit) {
        const auto want = chunked<32>(64);
        EXPECT_TRUE(same_bits(chunked<1>(64), want));
        EXPECT_TRUE(same_bits(chunked<8>(64), want));
        EXPECT_TRUE(same_bits(chunked<64>(64), want));
        EXPECT_TRUE(same_bits(chunked<199>(64), want));
        EXPECT_TRUE(same_bits(chunked<8>(8), chunked<8>(1)));
        EXPECT_TRUE(same_bits(chunked<32>(1000), chunked<32>(1000)));
    }


    // --- The loop stage -----------------------------------------------------------------------

    /// A loop stage that copies its input through a workspace of its own, and counts its frames in
    /// its state.
    template <typename S, std::size_t Ch>
    struct through_workspace : catenae::one_to_one_immediate {
        using input_port  = catenae::port<S, Ch>;
        using output_port = catenae::port<S, Ch>;

        static constexpr bool is_in_place   = true;
        static constexpr bool rests_at_zero = true;

        struct state {
            std::uint64_t frames;
        };

        struct workspace {
            std::array<S, 64 * Ch> copy;
        };

        std::size_t run(state& st, workspace& ws, catenae::span<const S> in, catenae::span<S> out) const noexcept {
            const std::size_t n = in.size();
            for (std::size_t i = 0; i < n; ++i) {
                ws.copy[i] = in[i];
            }
            for (std::size_t i = 0; i < n; ++i) {
                out[i] = ws.copy[i];
            }
            st.frames += n / Ch;
            return n / Ch;
        }
    };

} // namespace


namespace catenae {

    template <typename S, std::size_t Ch>
    struct is_stage<through_workspace<S, Ch>> : std::true_type {};

} // namespace catenae


namespace {

    // The loop stage runs over each chunk's reads, its state in the stage's and its workspace in the
    // stage's, and a reset resets it: a loop of a chain or of a stage with a workspace of its own is
    // the same bits as the stages it holds.
    //
    // @relation(CAT-FEEDBACK-DELAY-012, scope=function)
    TEST(feedback_delay, ItsLoopStageRunsOverEachChunksReads) {
        using plain             = feedback_delay<float, 2, delay_read::hermite, catenae::gain<float, 2>, 64>;
        using copied            = feedback_delay<float, 2, delay_read::hermite, through_workspace<float, 2>, 64>;
        const auto chained_loop = catenae::chain(catenae::gain<float, 2>(1.0f, 0)) | dc_blocker<float, 2>{};
        using chained = feedback_delay<float, 2, delay_read::hermite, std::remove_const_t<decltype(chained_loop)>, 64>;
        using blocked = feedback_delay<float, 2, delay_read::hermite, dc_blocker<float, 2>, 64>;
        const auto      s = spec<float>(300, 0.3, 1000, 0, 0.7, 0.6, 0);
        runner<plain>   a(made<plain>(s, catenae::gain<float, 2>(1.0f, 0)));
        runner<copied>  b(made<copied>(s, through_workspace<float, 2>{}));
        runner<chained> c(made<chained>(s, chained_loop));
        runner<blocked> d(made<blocked>(s));
        const auto      in = noise<float>(2 * 5000, 23);
        EXPECT_TRUE(same_bits(through(a, in, 2, 100), through(b, in, 2, 100)));
        EXPECT_EQ(b.st->loop.frames, 5000u);
        EXPECT_TRUE(same_bits(through(c, in, 2, 100), through(d, in, 2, 100)));
        b.reset();
        EXPECT_EQ(b.st->loop.frames, 0u);
        static_assert(sizeof(typename copied::workspace) >= (2 * 64 * 2 * sizeof(float)) + (64 * 2 * sizeof(float)),
                      "the loop's workspace is the stage's");
    }


    // --- Latency and tails --------------------------------------------------------------------

    // Its latency is nominal 0; its tail the card's bound, its loop stage's tail in each period,
    // saturated; its practical tail without it; its residue 1e-6.
    //
    // @relation(CAT-FEEDBACK-DELAY-013, scope=function)
    TEST(feedback_delay, ItsLatencyIsTheInputsAndItsTailsTheCards) {
        using stage = feedback_delay<double, 2>;
        static_assert(!catenae::stage_traits<stage>::has_exact_latency, "nominal");
        const auto d = made<stage>(spec<double>(1000, 0.0, 1000, 0, 0.5, 1.0, 0));
        EXPECT_EQ(static_cast<double>(d.latency().nominal), 0.0);
        EXPECT_EQ(static_cast<double>(d.latency().deviation), 0.0);
        EXPECT_EQ(static_cast<double>(d.flush_residue()), static_cast<double>(1.0e-6f));
        // The design's table: tail_frames() and the practical tail over the DC blocker.
        struct row {
            std::uint32_t time;
            double        fb;
            std::size_t   tail, practical;
        };
        for (const row& r :
             {row{33, 0.5, 304548, 750}, row{33, -0.9, 2131824, 5238}, row{100, -0.5, 306022, 2224},
              row{400, -0.5, 312622, 8824}, row{1000, 0.5, 325822, 22024}, row{1000, -0.9, 2280742, 154156},
              row{4800, 0.5, 409422, 105624}, row{4800, 0.9, 2865942, 739356}}) {
            const auto s = made<stage>(spec<double>(r.time, 0.0, r.time, 0, r.fb, 1.0, 0));
            EXPECT_EQ(s.tail_frames(), r.tail) << r.time << " " << r.fb;
            EXPECT_EQ(s.practical_tail_frames(), r.practical) << r.time << " " << r.fb;
        }
        // A loop stage's tail is in each period.
        using delayed = feedback_delay<double, 1, delay_read::hermite, catenae::delay<double, 1, 1000>>;
        const auto e  = made<delayed>(spec<double>(4800, 0.0, 4800, 0, 0.5, 1.0, 0), catenae::delay<double, 1, 1000>{});
        EXPECT_EQ(e.tail_frames(), 127624u);
        EXPECT_EQ(e.practical_tail_frames(), 105624u);
        // A feedback of 0: one period.
        EXPECT_EQ((made<stage>(spec<double>(100, 0.0, 100, 0, 0.0, 1.0, 0)).tail_frames()), 101u + 13809u + 2u);
        // Saturated where the count passes a size.
        EXPECT_EQ(catenae::detail::feedback_saturated(std::uint64_t{1} << 40u, std::uint64_t{1} << 40u, 2), SIZE_MAX);
        EXPECT_EQ(catenae::detail::feedback_saturated(3, 5, 2), 17u);
    }

    /// The largest output after a full-scale tone in phase with the repeats, then `zeros` frames of
    /// silence: what the tail leaves.
    template <typename S>
    double left_after(double fb, std::uint32_t time, std::size_t zeros, std::size_t& built) {
        using stage = feedback_delay<S, 1, delay_read::hermite>;
        runner<stage>  r(made<stage>(spec<S>(time, 0.0, time, 0, fb, 1.0, 0)));
        std::vector<S> buffer(1000);
        double         peak    = 0.0;
        const auto     periods = static_cast<std::size_t>(r.stage.design().periods());
        for (std::size_t n = 0; n < (periods + 1u) * time; n += buffer.size()) {
            for (std::size_t i = 0; i < buffer.size(); ++i) {
                buffer[i] = static_cast<S>(std::sin(2.0 * 3.14159265358979323846 * static_cast<double>(n + i) / 100.0));
            }
            r.run(buffer.data(), buffer.data(), buffer.size(), 1);
            for (const S v : buffer) {
                peak = std::max(peak, std::fabs(static_cast<double>(v)));
            }
        }
        built       = static_cast<std::size_t>(peak);
        double most = 0.0;
        for (std::size_t n = 0; n < zeros + 1000; n += buffer.size()) {
            std::fill(buffer.begin(), buffer.end(), S{0});
            r.run(buffer.data(), buffer.data(), buffer.size(), 1);
            for (std::size_t i = 0; i < buffer.size(); ++i) {
                if (n + i >= zeros) {
                    most = std::max(most, std::fabs(static_cast<double>(buffer[i])));
                }
            }
        }
        return most;
    }

    // After its practical tail of zeros, a full-scale tone built up in phase with the repeats
    // leaves at most the residue, with the thread's flush-to-zero on and with it off (in the
    // boundary build: at audit the stage checks the build's setting).
    //
    // @relation(CAT-FEEDBACK-DELAY-014, scope=function)
    TYPED_TEST(feedback_delay_typed, AfterItsPracticalTailTheOutputIsWithinTheResidue) {
        using sample = TypeParam;
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<double> feedbacks = {0.5, 0.9};
#else
        const std::vector<double> feedbacks = {0.5, 0.9, 0.99};
#endif
        for (const bool on : {true, false}) {
            if (catenae::detail::k_audit_level
                && catenae::detail::k_subnormal_control<sample> && on != (CATENAE_FLUSH_TO_ZERO != 0)) {
                continue;
            }
            const catenae_test::flush_to_zero_scope scope(on);
            for (const double fb : feedbacks) {
                using stage       = feedback_delay<sample, 1, delay_read::hermite>;
                const auto  tail  = made<stage>(spec<sample>(1000, 0.0, 1000, 0, fb, 1.0, 0)).practical_tail_frames();
                std::size_t built = 0;
                EXPECT_LE(left_after<sample>(fb, 1000, tail, built), 1e-6) << fb;
                EXPECT_GE(built, fb > 0.95 ? 50u : (fb > 0.6 ? 9u : 1u)) << fb;
            }
        }
    }


    // --- The controlled form ------------------------------------------------------------------

    template <typename S>
    using controlled = feedback_delay<S, 2, delay_read::hermite, dc_blocker<S, 2>, 32, feedback_delay_control::frames>;

    /// A time moving between `low` and `high` frames.
    template <typename S>
    auto sweep(double low, double high) {
        return [low, high](std::size_t i) {
            const double x = 0.5 + (0.5 * std::sin(static_cast<double>(i) * 0.0123));
            return static_cast<S>(low + ((high - low) * x));
        };
    }

    // Its time is a control of unit::frames a frame, the read point itself: under a control that
    // does not move it is the stage at that time at rest; a control below the least time is the
    // least, above the longest the longest, and one not a number the least; run_held reads at the
    // last control or, before any, the design's time; a chain gives it the control.
    //
    // @relation(CAT-FEEDBACK-DELAY-015, scope=function)
    TYPED_TEST(feedback_delay_typed, ItsTimeIsAControlOfFramesHeldToItsRange) {
        using sample = TypeParam;
        using stage  = controlled<sample>;
        static_assert(
            std::is_same<typename stage::controls,
                         catenae::control_list<catenae::control_port_for<sample, catenae::unit::frames>>>::value,
            "a control of frames");
        static_assert(catenae::stage_traits<stage>::has_backing, "and a backing");
        const auto s = made<stage>(spec<sample>(500, 0.25, 2000, 480, 0.6, 0.7, 64));
        every_check_passes(s, catenae_test::signals(sweep<sample>(40.0, 1900.0)));
        // A steady control is the stage at that time at rest.
        using plain = feedback_delay<sample, 2>;
        EXPECT_TRUE(catenae_test::steady_control_is_its_design(
            s, catenae_test::signals([](std::size_t) { return static_cast<sample>(700.5); }),
            made<plain>(spec<sample>(700, 0.5, 2000, 480, 0.6, 0.7, 64)), 0.0));
        // The held run.
        const sample rest = s.design().time();
        EXPECT_EQ(static_cast<double>(rest), 500.25);
        EXPECT_TRUE(catenae_test::held_is_run_repeating(s, catenae_test::signals(sweep<sample>(40.0, 1900.0)),
                                                        catenae_test::signals([rest](std::size_t) { return rest; })));
        // The clamp.
        const sample least = sample{33}, most = sample{2000};
        const auto   wild = [](std::size_t i) -> sample {
            switch (i % 7) {
            case 0:
                return std::numeric_limits<sample>::quiet_NaN();
            case 1:
                return -std::numeric_limits<sample>::infinity();
            case 2:
                return std::numeric_limits<sample>::infinity();
            case 3:
                return sample{5};
            case 4:
                return sample{2500};
            default:
                return static_cast<sample>(100.0 + static_cast<double>(i % 1000));
            }
        };
        const auto clamp = [least, most](sample c) {
            return std::isnan(c) ? least : (c < least ? least : (c > most ? most : c));
        };
        EXPECT_TRUE(catenae_test::wild_control_is_clamped(s, catenae_test::signals(wild), std::make_tuple(clamp)));
        // A chain gives the stage its control.
        const auto          in = noise<sample>(2 * 512, 3);
        std::vector<sample> time(512);
        for (std::size_t i = 0; i < time.size(); ++i) {
            time[i] = sweep<sample>(40.0, 1900.0)(i);
        }
        runner<stage>       alone(s);
        std::vector<sample> want(in.size());
        alone.run(in.data(), want.data(), time.data(), 512, 2);
        const auto          strip = catenae::chain(s);
        auto                m     = std::make_unique<catenae::memory_of<decltype(strip)>>();
        std::vector<sample> line(s.backing_size());
        strip.reset(*m, catenae::backing<stage>(line));
        std::vector<sample> got(in.size());
        EXPECT_EQ(strip.process(*m, catenae::span<const sample>(in), catenae::span<sample>(got),
                                catenae::control<stage, catenae::unit::frames>(time)),
                  512U);
        EXPECT_TRUE(same_bits(got, want));
    }

    // The controlled float form at a longest past 2^24 frames, a control of +inf: every read is
    // inside its line, its whole frames held in integers.
    //
    // @relation(CAT-FEEDBACK-DELAY-015, scope=function)
    TEST(feedback_delay, AFloatControlPastTwoToThe24ReadsInsideItsLine) {
        using stage = feedback_delay<float, 1, delay_read::truncated, unity<float>, 32, feedback_delay_control::frames>;
        runner<stage> r(made<stage>(spec<float>(33, 0.0, 16777219u, 0, 0.0, 1.0, 0), unity<float>(1.0f, 0)), 64);
        std::fill(r.line.begin() + static_cast<std::ptrdiff_t>(r.stage.backing_size()), r.line.end(),
                  std::numeric_limits<float>::quiet_NaN());
        std::vector<float> in(64, 0.0f), out(64), time(64, std::numeric_limits<float>::infinity());
        bool               finite = true;
        for (int k = 0; k < 16; ++k) {
            r.run(in.data(), out.data(), time.data(), 64, 1);
            finite = finite && std::all_of(out.begin(), out.end(), [](float v) { return std::isfinite(v); });
        }
        EXPECT_TRUE(finite);
    }


    // --- TapTools' delay ----------------------------------------------------------------------

    /// The largest difference from TapTools' delay over its output's peak: stereo noise for half
    /// the calls, then its repeats.
    template <typename S, delay_read Read>
    double against_taptools(double frames, double fb, double mix, std::size_t calls) {
        constexpr std::size_t                  ch = 2, longest = 9600, n = 64;
        feedback_delay_support::taptools_delay model(ch, longest, Read == delay_read::hermite, fb, mix);
        const auto                             whole = static_cast<std::uint32_t>(frames);
        using stage                                  = feedback_delay<S, ch, Read>;
        runner<stage> e(made<stage>(spec<S>(whole, frames - static_cast<double>(whole), longest, 0, fb, mix, 0)));
        // The model reads where the stage does: the whole frames and the fraction in S.
        const double        time = static_cast<double>(whole) + static_cast<double>(e.stage.design().read().fraction);
        std::uint32_t       seed = 7u;
        std::vector<double> ind(n * ch), a(n * ch);
        std::vector<S>      in(n * ch), b(n * ch);
        double              most = 0.0, peak = 0.0;
        for (std::size_t call = 0; call < calls; ++call) {
            for (std::size_t i = 0; i < in.size(); ++i) {
                in[i]  = call < calls / 2 ? static_cast<S>(feedback_delay_support::noise(seed)) : S{0};
                ind[i] = static_cast<double>(in[i]);
            }
            model.run(ind.data(), a.data(), n, nullptr, time);
            e.run(in.data(), b.data(), n, ch);
            for (std::size_t i = 0; i < a.size(); ++i) {
                most = std::max(most, std::fabs(a[i] - static_cast<double>(b[i])));
                peak = std::max(peak, std::fabs(a[i]));
            }
        }
        return most / peak;
    }

    /// The controlled form against TapTools' modulated delay, an LFO of 0.5 Hz at 48 kHz between
    /// 200 and 600 frames.
    template <typename S>
    double against_taptools_modulated(double fb, std::size_t calls) {
        constexpr std::size_t                  ch = 2, longest = 9600, n = 64;
        feedback_delay_support::taptools_delay model(ch, longest, true, fb, 1.0);
        using stage = feedback_delay<S, ch, delay_read::hermite, dc_blocker<S, ch>, 32, feedback_delay_control::frames>;
        runner<stage>       e(made<stage>(spec<S>(480, 0.0, longest, 0, fb, 1.0, 0)));
        std::uint32_t       seed = 11u;
        std::vector<double> ind(n * ch), a(n * ch), dtime(n);
        std::vector<S>      in(n * ch), b(n * ch), time(n);
        double              most = 0.0, peak = 0.0;
        std::size_t         m = 0;
        for (std::size_t call = 0; call < calls; ++call) {
            for (std::size_t f = 0; f < n; ++f, ++m) {
                time[f] = static_cast<S>(
                    400.0 + (200.0 * std::sin(2.0 * 3.14159265358979323846 * 0.5 / 48000.0 * static_cast<double>(m))));
                dtime[f] = static_cast<double>(time[f]);
                for (std::size_t c = 0; c < ch; ++c) {
                    in[(f * ch) + c]  = call < calls / 2 ? static_cast<S>(feedback_delay_support::noise(seed)) : S{0};
                    ind[(f * ch) + c] = static_cast<double>(in[(f * ch) + c]);
                }
            }
            model.run(ind.data(), a.data(), n, dtime.data(), 0.0);
            e.run(in.data(), b.data(), time.data(), n, ch);
            for (std::size_t i = 0; i < a.size(); ++i) {
                most = std::max(most, std::fabs(a[i] - static_cast<double>(b[i])));
                peak = std::max(peak, std::fabs(a[i]));
            }
        }
        return most / peak;
    }

    // Its output is TapTools' delay's, carried as a model in double, at any time, with a fraction
    // and without, at a feedback to 0.99, within 1e-5 of its peak in float and 1e-11 in double;
    // its controlled form TapTools' modulated delay's the same.
    //
    // @relation(CAT-FEEDBACK-DELAY-016, scope=function)
    TYPED_TEST(feedback_delay_typed, ItsOutputIsTapToolsDelaysWithinItsBound) {
        using sample       = TypeParam;
        const double bound = std::is_same<sample, float>::value ? 1e-5 : 1e-11;
#if defined(CATENAE_TEST_EMULATED)
        constexpr std::size_t     calls     = 500;
        const std::vector<double> times     = {100.6, 4800.375};
        const std::vector<double> feedbacks = {0.5, 0.99};
#else
        constexpr std::size_t     calls     = 3000;
        const std::vector<double> times     = {100.6, 1790.88, 4800.375, 7205.904};
        const std::vector<double> feedbacks = {0.0, 0.5, 0.9, 0.99};
#endif
        for (const double t : times) {
            for (const double fb : feedbacks) {
                EXPECT_LE((against_taptools<sample, delay_read::hermite>(t, fb, 0.7, calls)), bound) << t << " " << fb;
                EXPECT_LE((against_taptools<sample, delay_read::hermite>(t, fb, 1.0, calls)), bound) << t << " " << fb;
                EXPECT_LE((against_taptools<sample, delay_read::truncated>(t, fb, 1.0, calls)), bound)
                    << t << " " << fb;
            }
        }
        EXPECT_LE(against_taptools_modulated<sample>(0.5, calls), bound);
        EXPECT_LE(against_taptools_modulated<sample>(0.9, calls), bound);
    }

} // namespace
