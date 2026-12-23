/// @file test_feedback_delay_fixed.cpp
/// @brief The feedback delay in q15, q31 and Q4.27: bit for bit against the stage written again
/// from its requirements (feedback_delay_fixed_support.h), its designer in integers, and its floors,
/// its rest and its glide against `double` as Limits (include/catenae/feedback_delay.h;
/// docs/design/feedback_delay.md 8.2).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <memory>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/dc_blocker.h"
#include "catenae/feedback_delay.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "feedback_delay_fixed_support.h"
#include "feedback_delay_support.h"

namespace {

    using catenae::dc_blocker;
    using catenae::delay_read;
    using catenae::feedback_delay;
    using catenae::feedback_delay_control;
    using catenae::feedback_delay_spec;
    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using catenae::status;
    using catenae::storage_t;
    using feedback_delay_fixed_support::model;
    using feedback_delay_fixed_support::settings_of;
    using feedback_delay_support::runner;
    using feedback_delay_support::same_bits;

    /// One whole, 2^F, of the format `S`.
    template <typename S>
    constexpr double whole = static_cast<double>(std::int64_t{1} << catenae::format_traits<S>::fraction_bits);

    /// x in Q1.30, rounded half up.
    std::int32_t q30(double x) {
        return static_cast<std::int32_t>(std::floor((x * 1073741824.0) + 0.5));
    }

    /// x of a frame in Q0.32, rounded down.
    std::uint32_t q32(double x) {
        return static_cast<std::uint32_t>(std::floor(x * 4294967296.0));
    }

    /// A spec in the order of its members, the gains and the fraction as numbers.
    template <typename S>
    feedback_delay_spec<S> spec(std::uint32_t frames, double fraction, std::uint32_t longest, std::uint32_t glide,
                                double feedback, double mix, std::uint32_t ramp) {
        return feedback_delay_spec<S>{frames, q32(fraction), longest, glide, q30(feedback), q30(mix), ramp};
    }

    template <typename Stage, typename S>
    typename Stage::design_type design_of(const feedback_delay_spec<S>& s) {
        const auto d = Stage::design_type::from_spec(s);
        EXPECT_TRUE(d.has_value());
        return *d;
    }

    template <typename Stage, typename S>
    Stage made(const feedback_delay_spec<S>& s) {
        return Stage(design_of<Stage>(s));
    }

    /// `n` words uniform on [-amplitude, amplitude) of the format's whole, from a sequence of `seed`.
    template <typename S>
    std::vector<storage_t<S>> words(std::size_t n, std::uint32_t seed, double amplitude) {
        std::vector<storage_t<S>> out(n);
        for (auto& v : out) {
            const double u = amplitude * feedback_delay_support::noise(seed) * whole<S>;
            const double r = std::floor(u);
            v              = feedback_delay_fixed_support::format<S>::saturated(static_cast<std::int64_t>(r));
        }
        return out;
    }

    /// `in` through a runner in calls of `call` frames.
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

    /// `in` through the model in the same calls.
    template <typename Model>
    std::vector<typename Model::word> through(Model& m, const std::vector<typename Model::word>& in, std::size_t ch,
                                              std::size_t call) {
        std::vector<typename Model::word> out;
        const std::size_t                 frames = in.size() / ch;
        for (std::size_t at = 0; at < frames; at += call) {
            const std::size_t                       n = std::min(call, frames - at);
            const std::vector<typename Model::word> part(in.begin() + static_cast<std::ptrdiff_t>(at * ch),
                                                         in.begin() + static_cast<std::ptrdiff_t>((at + n) * ch));
            const auto                              y = m.run(part);
            out.insert(out.end(), y.begin(), y.end());
        }
        return out;
    }

    /// The index of the first word where two buffers differ, or their size.
    template <typename W>
    std::size_t first_difference(const std::vector<W>& a, const std::vector<W>& b) {
        std::size_t i = 0;
        while (i < a.size() && i < b.size() && a[i] == b[i]) {
            ++i;
        }
        return i;
    }

    template <typename S>
    class feedback_delay_fixed : public ::testing::Test {};

    using formats = ::testing::Types<q15, q31, q4_27>;
    TYPED_TEST_SUITE(feedback_delay_fixed, formats, );


    // --- The design ---------------------------------------------------------------------------

    // In fixed point a spec's fraction counts 2^-32 frames and its feedback and mix are Q1.30; the
    // designer refuses a feedback of ±1 or past, a mix outside [0, 1] and a longest time past Q23.8's
    // 8,388,607 frames, and makes its words in integers: the glide's one word, the gains c(mix) and
    // c(1 - mix) in Q1.30, the count of repeats, and the time in Q23.8.
    //
    // @relation(CAT-FEEDBACK-DELAY-025, scope=function)
    TYPED_TEST(feedback_delay_fixed, ItsSpecAndDesignAreInIntegers) {
        using sample = TypeParam;
        using stage  = feedback_delay<sample, 1>;
        using design = typename stage::design_type;
        static_assert(std::is_same<typename feedback_delay_spec<sample>::fraction_type, std::uint32_t>::value
                          && std::is_same<typename feedback_delay_spec<sample>::gain_type, std::int32_t>::value,
                      "Q0.32 and Q1.30");
        static_assert(design::most_frames == 8388607u, "Q23.8's longest");
        static_assert(std::is_same<typename stage::control_type, std::int32_t>::value, "a control of Q23.8");
        const std::int32_t one = 1 << 30;
        const auto         ok  = feedback_delay_spec<sample>{100, 0x80000000u, 1000, 480, one - 1, one, 64};
        ASSERT_TRUE(design::from_spec(ok).has_value());
        EXPECT_TRUE(design::from_spec(ok.with_feedback(-(one - 1))).has_value());
        EXPECT_EQ(design::from_spec(ok.with_feedback(one)).error(), status::invalid_argument);
        EXPECT_EQ(design::from_spec(ok.with_feedback(-one)).error(), status::invalid_argument);
        EXPECT_EQ(design::from_spec(ok.with_mix(one + 1)).error(), status::invalid_argument);
        EXPECT_EQ(design::from_spec(ok.with_mix(-1)).error(), status::invalid_argument);
        EXPECT_TRUE(design::from_spec(ok.with_mix(0)).has_value());
        EXPECT_TRUE(design::from_spec(ok.with_longest_frames(8388607u)).has_value());
        EXPECT_EQ(design::from_spec(ok.with_longest_frames(8388608u)).error(), status::out_of_range);
        EXPECT_EQ(design::from_spec(ok.with_frames(1000)).error(), status::out_of_range); // its fraction counted
        EXPECT_TRUE(design::from_spec(ok.with_frames(1000).with_fraction(0u)).has_value());
        EXPECT_EQ(design::from_spec(ok.with_frames(32)).error(), status::out_of_range);
        EXPECT_EQ(design::from_spec(ok.with_glide_frames((1u << 24u) + 1u)).error(), status::out_of_range);
        // Its words.
        const design d = *design::from_spec(ok.with_mix(0));
        EXPECT_EQ(d.time(), (100 << 8) | 0x80);
        EXPECT_EQ(d.read().fraction, 0x80000000u);
        EXPECT_EQ(d.dry(), one);
        EXPECT_EQ(d.wet(), 0);
        const design half = *design::from_spec(ok.with_mix(one / 2));
        EXPECT_EQ(half.dry(), half.wet());
        EXPECT_EQ(half.dry(), static_cast<std::int32_t>(feedback_delay_fixed_support::mix_gain(one / 2)));
        const auto g = catenae::detail::glide_fixed(480u);
        EXPECT_EQ(d.glide().mantissa, g.mantissa);
        EXPECT_EQ(d.glide().shift, g.shift);
        EXPECT_EQ(d.glide().sigma, 4);
        EXPECT_EQ(d.repeats(), catenae::detail::feedback_delay_repeats_fixed(one - 1));
        // A truncated read drops the fraction.
        using truncated = feedback_delay<sample, 1, delay_read::truncated>;
        const auto t    = *truncated::design_type::from_spec(ok.with_frames(1000));
        EXPECT_EQ(t.read().fraction, 0u);
        EXPECT_EQ(t.time(), 1000 << 8);
    }


    // --- At rest, the glide, the ramps and the control, bit for bit ---------------------------

    template <typename S, delay_read Read>
    void rest_is_its_model(double feedback, double mix, double amplitude) {
        using stage         = feedback_delay<S, 2, Read, dc_blocker<S, 2>, 16>;
        const auto        s = made<stage>(spec<S>(70, 0.37, 300, 0, feedback, mix, 0));
        runner<stage>     r(s);
        model<S, 2, Read> m(settings_of(s.design()), stage::design_type::least_frames);
        auto              in = words<S>(2 * 3000, 11u, amplitude);
        in.resize(2 * 4000, 0);
        const auto got  = through(r, in, 2, 61);
        const auto want = through(m, in, 2, 61);
        EXPECT_EQ(first_difference(got, want), got.size()) << feedback << " " << mix << " " << amplitude;
        // In place.
        runner<stage> again(s);
        auto          inplace = in;
        for (std::size_t at = 0; at < 4000; at += 61) {
            const std::size_t n = std::min<std::size_t>(61, 4000 - at);
            again.run(inplace.data() + (at * 2), inplace.data() + (at * 2), n, 2);
        }
        EXPECT_TRUE(same_bits(inplace, got));
    }

    // Each frame reads its line, rounded once half up and saturated; the line takes the input and
    // the feedback times the loop stage's output rounded toward zero, saturated; the output is the
    // input and the read times their gains summed exactly, rounded once half up and saturated.
    //
    // @relation(CAT-FEEDBACK-DELAY-026, scope=function)
    TYPED_TEST(feedback_delay_fixed, AtRestEachFrameIsItsModel) {
        using sample = TypeParam;
        for (const double fb : {0.9, -0.9, 0.5}) {
            rest_is_its_model<sample, delay_read::truncated>(fb, 0.4, 0.5);
            rest_is_its_model<sample, delay_read::linear>(fb, 0.4, 0.5);
            rest_is_its_model<sample, delay_read::hermite>(fb, 0.4, 0.5);
        }
        // Repeats that pass full scale saturate in the line and at the output.
        rest_is_its_model<sample, delay_read::hermite>(0.999, 0.7, 1.0);
        rest_is_its_model<sample, delay_read::linear>(-0.999, 1.0, 1.0);
    }

    template <typename S>
    void glide_is_its_model(std::uint32_t glide) {
        using stage                         = feedback_delay<S, 1, delay_read::hermite, dc_blocker<S, 1>, 16>;
        auto                             sp = spec<S>(900, 0.25, 9000, glide, 0.6, 0.5, 0);
        stage                            s  = made<stage>(sp);
        runner<stage>                    r(s);
        model<S, 1, delay_read::hermite> m(settings_of(s.design()), stage::design_type::least_frames);
        const auto                       in   = words<S>(3500u + (12u * glide), 7u, 0.5); // what the calls take
        std::size_t                      at   = 0;
        const auto                       call = [&](std::size_t frames) {
            ASSERT_LE(at + frames, in.size()) << "glide " << glide;
            const std::vector<storage_t<S>> part(in.begin() + static_cast<std::ptrdiff_t>(at),
                                                                       in.begin() + static_cast<std::ptrdiff_t>(at + frames));
            std::vector<storage_t<S>>       got(frames);
            r.run(part.data(), got.data(), frames, 1);
            const auto want = m.run(part);
            EXPECT_EQ(first_difference(got, want), frames) << "glide " << glide << " at " << at;
            EXPECT_EQ(r.st->position, m.position()) << "glide " << glide << " at " << at;
            EXPECT_EQ(r.st->gliding != 0u, m.gliding());
            at += frames;
        };
        const auto redesign = [&](std::uint32_t frames, double fraction, std::uint32_t g) {
            sp = sp.with_frames(frames).with_fraction(q32(fraction)).with_glide_frames(g);
            r.stage.set_design(design_of<stage>(sp));
            m.set(settings_of(r.stage.design()));
        };
        call(500);
        redesign(100, 0.75, glide); // shorter: the pitch bends up
        call(3 * glide + 40);
        redesign(5000, 0.5, glide); // mid-glide or after, longer
        call(glide / 2 + 17);
        redesign(1200, 0.0, glide); // again, mid-glide
        for (int k = 0; k < 8; ++k) {
            call(glide + 333);
        }
        redesign(4000, 0.125, 0); // a glide of 0 jumps, one running included
        call(200);
        EXPECT_FALSE(m.gliding());
    }

    // A new time is glided to from where the read point is, at the speed it has: P steps by v
    // rounded away from zero, v' = v - a (2 v + a e) with each product of a rounded half up, and
    // the glide ends where its error and its speed were under 2^-20 frames; a glide of 0 jumps.
    //
    // @relation(CAT-FEEDBACK-DELAY-027, scope=function)
    TYPED_TEST(feedback_delay_fixed, AGlideIsItsModelInIntegers) {
        using sample = TypeParam;
        for (const std::uint32_t g : {1u, 5u, 20u, 480u, 4800u}) {
            glide_is_its_model<sample>(g);
        }
    }

    /// A glide of `from` frames, 900 to 6000 frames, given a length of `to` after `after` frames:
    /// the stage against its model, and the read point's next step against the speed it had.
    template <typename S>
    void speed_is_kept(std::uint32_t from, std::uint32_t to, std::size_t after) {
        using stage                        = feedback_delay<S, 1, delay_read::linear, dc_blocker<S, 1>, 16>;
        auto                            sp = spec<S>(900, 0.25, 9000, from, 0.5, 0.5, 0);
        runner<stage>                   r(made<stage>(sp));
        model<S, 1, delay_read::linear> m(settings_of(r.stage.design()), stage::design_type::least_frames);
        const auto                      in   = words<S>(200u + after + 1u + 3000u, 11u, 0.5);
        std::size_t                     at   = 0;
        const auto                      call = [&](std::size_t frames) {
            ASSERT_LE(at + frames, in.size());
            const std::vector<storage_t<S>> part(in.begin() + static_cast<std::ptrdiff_t>(at),
                                                                      in.begin() + static_cast<std::ptrdiff_t>(at + frames));
            std::vector<storage_t<S>>       got(frames);
            r.run(part.data(), got.data(), frames, 1);
            EXPECT_EQ(first_difference(got, m.run(part)), frames) << from << " to " << to << " at " << at;
            EXPECT_EQ(r.st->position, m.position()) << from << " to " << to << " at " << at;
            EXPECT_EQ(r.st->speed, m.speed()) << from << " to " << to << " at " << at;
            EXPECT_EQ(r.st->gliding != 0u, m.gliding());
            at += frames;
        };
        const auto redesign = [&](const feedback_delay_spec<S>& next) {
            sp = next;
            r.stage.set_design(design_of<stage>(sp));
            m.set(settings_of(r.stage.design()));
        };
        call(200);
        redesign(sp.with_frames(6000));
        call(after);
        ASSERT_NE(r.st->gliding, 0u) << "the glide of " << from << " still runs";
        const std::int64_t point = r.st->position;
        const std::int64_t speed = r.st->speed;
        const int          sigma = r.stage.design().glide().sigma;
        ASSERT_EQ(r.st->carry.sigma, sigma);
        ASSERT_LT(std::fabs(static_cast<double>(speed)), 9007199254740992.0) << "exact in a double";
        redesign(sp.with_glide_frames(to));
        call(1);
        const int next = r.stage.design().glide().sigma;
        ASSERT_NE(next, sigma) << "the two lengths are of two scales";
        EXPECT_EQ(r.st->carry.sigma, next);
        // The step is the speed it had, in 2^-32 frames: less what the narrower word drops, under
        // one of its last bits, and the step's rounding away from zero, under 2^-32 frames.
        const double had   = std::ldexp(static_cast<double>(speed), -sigma);
        const double step  = static_cast<double>(r.st->position - point);
        const double bound = 1.0 + std::ldexp(1.0, next < 0 ? -next : 0);
        EXPECT_LE(std::fabs(step - had), bound) << from << " to " << to << ": " << step << " against " << had;
        EXPECT_GT(std::fabs(had), 4294967296.0 / 64.0) << "a speed a factor of two would show";
        call(3000);
    }

    // A glide's new length, set while it runs, keeps the speed the read point has: its word is
    // taken to the new length's scale, toward zero where the scale narrows, so the next step is
    // the speed the glide had, in frames a frame, and not that speed times a power of two.
    //
    // @relation(CAT-FEEDBACK-DELAY-027, scope=function)
    TYPED_TEST(feedback_delay_fixed, ARunningGlideKeepsItsSpeedAtANewLength) {
        using sample = TypeParam;
        speed_is_kept<sample>(20u, 4800u, 9u);     // sigma 0 to 8
        speed_is_kept<sample>(4800u, 20u, 2000u);  // 8 to 0
        speed_is_kept<sample>(1u, 480u, 1u);       // -4 to 4, the speed the whole jump a frame
        speed_is_kept<sample>(480u, 1u, 200u);     // 4 to -4
        speed_is_kept<sample>(5u, 100000u, 3u);    // -2 to 12
        speed_is_kept<sample>(100000u, 5u, 2500u); // 12 to -2
    }

    // A speed too large for the wider word is held to 2^61 of it: a jump of 8,000 frames at a glide
    // of one frame, 7,979 frames a frame after its first, given a glide of 2^24 frames, whose word
    // holds under 2,048 frames a frame. The read point then runs past the line at 512 frames a
    // frame, every read held to the longest time, and a glide of one frame brings it back.
    //
    // @relation(CAT-FEEDBACK-DELAY-027, CAT-FEEDBACK-DELAY-008, scope=function)
    TYPED_TEST(feedback_delay_fixed, ASpeedPastTheWiderWordIsHeld) {
        using sample = TypeParam;
        using stage  = feedback_delay<sample, 1, delay_read::hermite, dc_blocker<sample, 1>, 16>;
        auto                                  sp = spec<sample>(900, 0.0, 9000, 1, 0.5, 0.5, 0);
        runner<stage>                         r(made<stage>(sp));
        model<sample, 1, delay_read::hermite> m(settings_of(r.stage.design()), stage::design_type::least_frames);
        const auto                            in   = words<sample>(6000u, 13u, 0.5);
        std::size_t                           at   = 0;
        const auto                            call = [&](std::size_t frames) {
            ASSERT_LE(at + frames, in.size());
            const std::vector<storage_t<sample>> part(in.begin() + static_cast<std::ptrdiff_t>(at),
                                                                                 in.begin() + static_cast<std::ptrdiff_t>(at + frames));
            std::vector<storage_t<sample>>       got(frames);
            r.run(part.data(), got.data(), frames, 1);
            EXPECT_EQ(first_difference(got, m.run(part)), frames) << "at " << at;
            EXPECT_EQ(r.st->position, m.position()) << "at " << at;
            EXPECT_EQ(r.st->speed, m.speed()) << "at " << at;
            at += frames;
        };
        const auto redesign = [&](const feedback_delay_spec<sample>& next) {
            sp = next;
            r.stage.set_design(design_of<stage>(sp));
            m.set(settings_of(r.stage.design()));
        };
        call(100);
        redesign(sp.with_frames(8900));
        call(1);
        EXPECT_GT(r.st->speed, std::int64_t{7900} << 28u) << "the jump a frame, at 28 bits";
        redesign(sp.with_glide_frames(1u << 24u));
        call(1);
        EXPECT_EQ(r.st->carry.sigma, 20);
        EXPECT_LE(r.st->speed, std::int64_t{1} << 61u);
        EXPECT_GT(r.st->speed, (std::int64_t{1} << 61u) - (std::int64_t{1} << 42u)) << "held, and a step slower";
        call(3000);
        EXPECT_GT(r.st->position, std::int64_t{1000000} << 32u) << "past the line";
        redesign(sp.with_frames(2000).with_glide_frames(1)); // back: 2^61 at 52 bits is 512 frames a frame at 28
        call(1);
        EXPECT_EQ(r.st->carry.sigma, -4);
        call(40);
        EXPECT_EQ(r.st->gliding, 0u);
        EXPECT_EQ(r.st->position, std::int64_t{2000} << 32u);
        call(500);
    }

    /// A chain of designs that carries the read point to its word's end: a glide of one frame toward
    /// the far end for a frame and one of 2,047 frames back until the point turns, twice, then
    /// glides of 2^(sigma + 5) - 1 frames at rising sigma toward alternate ends, each taken up while
    /// the speed is high. Every design is one the designer accepts, on a line of 20,000 frames.
    struct retime {
        bool          far;    ///< toward the end the chain did not start at
        std::uint32_t glide;  ///< the design's glide_frames
        std::size_t   frames; ///< the frames run with it
    };

    constexpr retime k_runaway[] = {{true, 1u, 1u},     {false, 2047u, 308u}, {true, 1u, 1u},      {false, 2047u, 309u},
                                    {true, 1u, 1u},     {false, 127u, 7u},    {true, 255u, 11u},   {false, 511u, 20u},
                                    {true, 1023u, 36u}, {false, 2047u, 66u},  {true, 4095u, 3000u}};

    /// The chain from the least time (`up`) or from the longest, the stage against the model on
    /// every call: the point reaches its word's end on the far side, is held there, and a glide of
    /// one frame then brings it back to rest.
    template <typename S, delay_read Read>
    void runaway_is_held(bool up) {
        using stage                     = feedback_delay<S, 1, Read, dc_blocker<S, 1>, 16>;
        constexpr std::uint32_t longest = 20000u;
        constexpr std::uint32_t least   = stage::design_type::least_frames;
        constexpr std::int64_t  top     = std::numeric_limits<std::int64_t>::max();
        constexpr std::int64_t  bottom  = std::numeric_limits<std::int64_t>::min();
        const std::uint32_t     near    = up ? least : longest;
        const std::uint32_t     far     = up ? longest : least;
        auto                    sp      = spec<S>(near, 0.0, longest, 0, 0.5, 0.5, 0);
        runner<stage>           r(made<stage>(sp));
        model<S, 1, Read>       m(settings_of(r.stage.design()), least);
        const auto              in       = words<S>(8000u, 29u, 0.5);
        std::size_t             at       = 0;
        std::size_t             at_end   = 0; // the frames the point stood at its word's end
        std::size_t             mismatch = 0;
        const auto              call     = [&](std::size_t frames) {
            ASSERT_LE(at + frames, in.size());
            const std::vector<storage_t<S>> part(in.begin() + static_cast<std::ptrdiff_t>(at),
                                                                  in.begin() + static_cast<std::ptrdiff_t>(at + frames));
            std::vector<storage_t<S>>       got(frames);
            r.run(part.data(), got.data(), frames, 1);
            mismatch += first_difference(got, m.run(part)) == frames ? 0u : 1u;
            mismatch += r.st->position == m.position() && r.st->speed == m.speed() ? 0u : 1u;
            at_end += r.st->position == (up ? top : bottom) ? frames : 0u;
            at += frames;
        };
        const auto redesign = [&](const feedback_delay_spec<S>& next) {
            sp = next;
            r.stage.set_design(design_of<stage>(sp));
            m.set(settings_of(r.stage.design()));
        };
        call(64);
        for (const retime& step : k_runaway) {
            redesign(sp.with_frames(step.far ? far : near).with_glide_frames(step.glide));
            for (std::size_t f = 0; f < step.frames; ++f) {
                call(1);
            }
        }
        EXPECT_EQ(mismatch, 0u) << "the stage against the model, a frame a call";
        EXPECT_GT(at_end, 100u) << "the point reaches its word's end and is held there";
        EXPECT_LE(r.st->speed, std::int64_t{1} << 61u);
        EXPECT_GE(r.st->speed, -(std::int64_t{1} << 61u));
        redesign(sp.with_frames(2000).with_glide_frames(1));
        for (std::size_t f = 0; f < 200u; ++f) {
            call(1);
        }
        EXPECT_EQ(mismatch, 0u);
        EXPECT_EQ(r.st->gliding, 0u) << "a glide of one frame brings it back";
        EXPECT_EQ(r.st->position, std::int64_t{2000} << 32u);
        call(500);
        EXPECT_EQ(mismatch, 0u);
    }

    // A speed carried into slower and slower glides takes the read point to the end of its word,
    // 2^31 frames either way, where it is held: the step that moves it saturates, the error from its
    // goal is taken inside the word, and the speed stays within 2^61. The chain is eleven designs
    // over 761 frames; without the hold the step's sum leaves int64 on the last of them, which the
    // sanitizers' leg would stop at.
    //
    // @relation(CAT-FEEDBACK-DELAY-036, CAT-FEEDBACK-DELAY-008, scope=function)
    TYPED_TEST(feedback_delay_fixed, AReadPointCarriedToItsWordsEndIsHeld) {
        using sample = TypeParam;
        runaway_is_held<sample, delay_read::linear>(true);
        runaway_is_held<sample, delay_read::linear>(false);
        runaway_is_held<sample, delay_read::hermite>(true);
        runaway_is_held<sample, delay_read::truncated>(false);
    }

    /// Whether a 128-bit value is inside int64.
    bool fits(feedback_delay_fixed_support::wide x) {
        const bool high = (x.lo >> 63u) != 0u;
        return feedback_delay_fixed_support::negative(x) ? x.hi == ~std::uint64_t{0} && high : x.hi == 0u && !high;
    }

    /// Where one step at the scale `sigma` takes the point `p` at the speed `v`: `v` rounded away
    /// from zero to the point's bits, at most 2^31 frames less the last bit of the speed's scale,
    /// the sum formed in 128 bits and held to int64.
    std::int64_t corner_point(int sigma, std::int64_t p, std::int64_t v) {
        using feedback_delay_fixed_support::wide;
        const std::uint64_t mag  = feedback_delay_fixed_support::magnitude(v);
        std::uint64_t       size = 0;
        if (sigma >= 0) {
            const auto bits = static_cast<unsigned>(sigma);
            size            = (mag >> bits) + ((mag & ((std::uint64_t{1} << bits) - 1u)) != 0u ? 1u : 0u);
        }
        else {
            const std::int64_t  last  = std::int64_t{1} << static_cast<unsigned>(-sigma);
            const std::uint64_t most  = (std::uint64_t{1} << 63u) - static_cast<std::uint64_t>(last);
            const wide          exact = feedback_delay_fixed_support::mul(static_cast<std::int64_t>(mag), last);
            size                      = exact.hi != 0u || exact.lo > most ? most : exact.lo;
        }
        const wide step  = {0u, size};
        const wide moved = feedback_delay_fixed_support::add(feedback_delay_fixed_support::from(p),
                                                             v < 0 ? feedback_delay_fixed_support::negate(step) : step);
        if (fits(moved)) {
            return static_cast<std::int64_t>(moved.lo);
        }
        return v < 0 ? std::numeric_limits<std::int64_t>::min() : std::numeric_limits<std::int64_t>::max();
    }

    /// One step of `g` from the point `p`, the speed `v` and the time `goal`: whether the error is
    /// the difference held to int64, 2 v + a e and the new speed, formed in 128 bits, are inside
    /// int64 before anything holds them, and the step's point is the moved point held to its word
    /// and its speed the new speed held to 2^61, or one unit toward the time where the speed and
    /// the new speed are both 0 and the glide does not end.
    bool corner_step_is_right(const catenae::detail::glide_fixed_words& g, std::int64_t p, std::int64_t goal,
                              std::int64_t v) {
        using feedback_delay_fixed_support::add;
        using feedback_delay_fixed_support::from;
        using feedback_delay_fixed_support::half_up;
        using feedback_delay_fixed_support::mul;
        using feedback_delay_fixed_support::negate;
        using feedback_delay_fixed_support::wide;
        constexpr std::int64_t bottom = std::numeric_limits<std::int64_t>::min();
        constexpr std::int64_t most   = std::int64_t{1} << 61u;
        const wide             whole  = add(from(p), negate(from(goal)));
        const std::int64_t     e      = catenae::detail::glide_error(p, goal);
        const std::int64_t     w      = half_up(mul(g.mantissa, e), static_cast<unsigned>(g.shift - g.sigma));
        const wide             sum    = add(add(from(v), from(v)), from(w));
        const wide             pull =
            from(half_up(mul(g.mantissa, static_cast<std::int64_t>(sum.lo)), static_cast<unsigned>(g.shift)));
        const wide    next     = add(from(v), negate(pull));
        const auto    n        = static_cast<std::int64_t>(next.lo);
        std::int64_t  position = p;
        std::int64_t  speed    = v;
        std::uint32_t gliding  = 1u;
        catenae::detail::glide_step_fixed(position, speed, gliding, goal, e, g);
        const bool         error_held = e == (fits(whole) ? static_cast<std::int64_t>(whole.lo) : bottom);
        const std::int64_t toward     = e > 0 ? -1 : 1; // one unit toward the time
        const std::int64_t want       = v == 0 && n == 0 ? toward : std::clamp(n, -most, most);
        const bool         stepped =
            gliding != 0u ? position == corner_point(g.sigma, p, v) && speed == want : position == goal && speed == 0;
        return error_held && fits(sum) && fits(next) && stepped;
    }

    // The step at its corners: a speed of 2^61 either way, a point at either end of its word or
    // beside it, a time from 0 to 2^31 - 3 frames, at glides of every sigma. The error is the
    // difference held to int64; 2 v + a e and the new speed, formed in 128 bits, are inside int64
    // before anything holds them; the step's point is the point moved by the speed, rounded away
    // from zero and at most 2^31 frames less the last bit of its scale, and held to its word, and
    // its speed the new speed held to 2^61, or one unit toward the time where the speed and the new
    // speed are both 0 short of it, which no corner is: two points at rest 12,765 x 2^-32 frames
    // from their time, at a glide of 48,000 frames, are stepped beside them.
    //
    // @relation(CAT-FEEDBACK-DELAY-036, scope=function)
    TEST(feedback_delay_fixed_step, ItsSumsStayInsideTheWordAtItsCorners) {
        constexpr std::int64_t top    = std::numeric_limits<std::int64_t>::max();
        constexpr std::int64_t bottom = std::numeric_limits<std::int64_t>::min();
        constexpr std::int64_t most   = std::int64_t{1} << 61u;
        const std::int64_t points[]   = {bottom,  bottom + 1, -(std::int64_t{1} << 32u), 0, std::int64_t{20000} << 32u,
                                         top - 1, top};
        const std::int64_t goals[]    = {0, std::int64_t{1} << 32u, std::int64_t{8388607} << 32u,
                                         std::int64_t{2147483645} << 32u};
        const std::int64_t speeds[]   = {-most, 1 - most, -1, 0, 1, most - 1, most};
        std::size_t        steps      = 0;
        std::size_t        wrong      = 0;
        for (std::uint32_t glide = 1u; glide <= (1u << 24u); glide = glide < 64u ? glide + 1u : glide * 2u) {
            const catenae::detail::glide_fixed_words g = catenae::detail::glide_fixed(glide);
            for (const std::int64_t p : points) {
                for (const std::int64_t goal : goals) {
                    for (const std::int64_t v : speeds) {
                        wrong += corner_step_is_right(g, p, goal, v) ? 0u : 1u;
                        ++steps;
                    }
                }
            }
        }
        const catenae::detail::glide_fixed_words banded = catenae::detail::glide_fixed(48000u);
        const std::int64_t                       time   = std::int64_t{20000} << 32u;
        for (const std::int64_t e : {std::int64_t{12765}, std::int64_t{-12765}}) {
            wrong += corner_step_is_right(banded, time + e, time, 0) ? 0u : 1u;
            ++steps;
        }
        EXPECT_EQ(wrong, 0u);
        EXPECT_EQ(steps, (82u * 7u * 4u * 7u) + 2u);
    }

    // --- The glide that would not end ---------------------------------------------------------

    /// v' = v - a (2 v + a e) by its definition, each product of a rounded half up, before any hold.
    std::int64_t next_speed(const catenae::detail::glide_fixed_words& g, std::int64_t e, std::int64_t v) {
        using feedback_delay_fixed_support::half_up;
        using feedback_delay_fixed_support::mul;
        const std::int64_t w = half_up(mul(g.mantissa, e), static_cast<unsigned>(g.shift - g.sigma));
        return v - half_up(mul(g.mantissa, (2 * v) + w), static_cast<unsigned>(g.shift));
    }

    /// The farthest error on one side of the time, up (`sign` 1) or down (-1), from which a speed of
    /// 0 gives a v' of 0, in 2^-32 frames: v' falls or stays as the error grows, so by halving.
    std::int64_t band_edge(const catenae::detail::glide_fixed_words& g, std::int64_t sign) {
        std::int64_t in  = 0;
        std::int64_t out = std::int64_t{1} << 40u;
        while (out - in > 1) {
            const std::int64_t mid = in + ((out - in) / 2);
            if (next_speed(g, sign * mid, 0) == 0) {
                in = mid;
            }
            else {
                out = mid;
            }
        }
        return in;
    }

    /// A count as `%lu` prints it: the boards' library prints `%zu` as "zu" and takes what follows
    /// it from the wrong argument.
    unsigned long printed(std::size_t count) {
        return static_cast<unsigned long>(count);
    }

    /// What a sweep of steps counted: the steps, those that were not the model's or not what the
    /// requirement says, those the mend made one unit, and the three kinds it must leave alone.
    struct mended_steps {
        std::size_t steps     = 0;
        std::size_t wrong     = 0;
        std::size_t crawls    = 0; ///< v and v' both 0 short of the time: one unit toward it
        std::size_t ended     = 0; ///< v and v' both 0 on the frame the glide ends
        std::size_t rest_only = 0; ///< v 0 and v' not
        std::size_t next_only = 0; ///< v' 0 and v not
    };

    /// One step of `g` from the error `e` and the speed `v`, the library's against the model's and
    /// against the requirement's words: the new speed is v' held to 2^61, but one unit toward the
    /// time where v and v' are both 0 and the glide does not end, and 0 where it ends.
    void mended_step(const catenae::detail::glide_fixed_words& g, std::int64_t e, std::int64_t v, mended_steps& n) {
        using linear                    = model<q31, 1, delay_read::linear>;
        constexpr std::int64_t most     = std::int64_t{1} << 61u;
        constexpr std::int64_t goal     = (std::int64_t{1000} << 32u) + 0x40000000;
        const std::int64_t     p        = goal + e;
        std::int64_t           position = p;
        std::int64_t           speed    = v;
        std::uint32_t          gliding  = 1u;
        catenae::detail::glide_step_fixed(position, speed, gliding, goal, catenae::detail::glide_error(p, goal), g);
        linear m(feedback_delay_fixed_support::settings{1000u, 0u, 9600u, g.mantissa, g.shift, g.sigma, 0, 0, 0u}, 33u);
        m.step_from(p, goal, v);
        const bool         same  = position == m.position() && speed == m.speed() && (gliding != 0u) == m.gliding();
        const std::int64_t next  = next_speed(g, e, v);
        const bool         both  = v == 0 && next == 0;
        const bool         ends  = gliding == 0u;
        const std::int64_t crawl = e > 0 ? -1 : 1;
        const std::int64_t want  = ends ? 0 : (both ? crawl : std::clamp(next, -most, most));
        n.steps += 1u;
        n.wrong += same && speed == want ? 0u : 1u;
        n.crawls += both && !ends ? 1u : 0u;
        n.ended += both && ends ? 1u : 0u;
        n.rest_only += v == 0 && next != 0 ? 1u : 0u;
        n.next_only += v != 0 && next == 0 ? 1u : 0u;
    }

    /// The steps of `g` over errors at the end's threshold and at the band's two edges, `up` and
    /// `down`, each a unit either side, and far from the time, and over speeds at 0, beside it, at
    /// the end's threshold and far from it.
    mended_steps mended_sweep(const catenae::detail::glide_fixed_words& g, std::int64_t up, std::int64_t down) {
        const std::int64_t end      = std::int64_t{1} << static_cast<unsigned>(12 + g.sigma);
        const std::int64_t far      = std::int64_t{1} << 40u;
        const std::int64_t errors[] = {0,        1,      4095,      4096,      4097,  up - 1, up,
                                       up + 1,   2 * up, far,       -1,        -4095, -4096,  -4097,
                                       1 - down, -down,  -down - 1, -2 * down, -far,  up / 2, -(down / 2)};
        const std::int64_t speeds[] = {0, 1, -1, 2, -2, 3, -3, end - 1, 1 - end, end, -end, far, -far};
        mended_steps       n;
        for (const std::int64_t e : errors) {
            for (const std::int64_t v : speeds) {
                mended_step(g, e, v, n);
            }
        }
        return n;
    }

    // The mend acts where, and only where, the speed is 0, v' is 0 and the glide does not end on
    // that frame: there the new speed is one unit toward the time, and everywhere else the step is
    // v' held to 2^61, or the end. Over glides of every sigma, errors at the end's threshold and at
    // the band's edges, the farthest from which a speed of 0 gives a v' of 0, and speeds at 0 and
    // beside it, the library's step is the model's and the requirement's words. Where the edge is
    // under 2^-20 frames, 4,096 units of 2^-32 frames, every such step ends its glide and the mend
    // has nothing to act on: at every negative sigma, and to a glide of 13,592 frames.
    //
    // @relation(CAT-FEEDBACK-DELAY-027, scope=function)
    TEST(feedback_delay_fixed_step, ASpeedOfZeroThatWouldStayZeroIsOneUnitTowardTheTime) {
        struct row {
            std::uint32_t glide;
            std::int64_t  edge; ///< the band's edge either way, or 0 where there is no band
        };
        const row    rows[] = {{1u, 0},
                               {2u, 0},
                               {15u, 0},
                               {16u, 0},
                               {480u, 0},
                               {4800u, 0},
                               {13592u, 0},
                               {13593u, 4098},
                               {16383u, 5951},
                               {16384u, 0},
                               {19221u, 0},
                               {19222u, 4096},
                               {48000u, 12765},
                               {480000u, 159556},
                               {(1u << 24u) - 1u, 6091433},
                               {1u << 24u, 3045716}};
        mended_steps all;
        for (const row& w : rows) {
            const auto         g    = catenae::detail::glide_fixed(w.glide);
            const std::int64_t up   = band_edge(g, 1);
            const std::int64_t down = band_edge(g, -1);
            const mended_steps n    = mended_sweep(g, up, down);
            std::printf("[ measured ] glide %u, sigma %d: a v' of 0 from rest to %ld units up and %ld down, %lu of %lu"
                        " steps made one unit\n",
                        static_cast<unsigned>(w.glide), static_cast<int>(g.sigma), static_cast<long>(up),
                        static_cast<long>(down), printed(n.crawls), printed(n.steps));
            EXPECT_EQ(n.wrong, 0u) << w.glide;
            EXPECT_EQ(up, down) << w.glide;
            EXPECT_EQ(up >= 4096 ? up : 0, w.edge) << w.glide;
            EXPECT_EQ(n.crawls > 0u, w.edge != 0) << w.glide << ": it acts where there is a band, and only there";
            all.steps += n.steps;
            all.crawls += n.crawls;
            all.ended += n.ended;
            all.rest_only += n.rest_only;
            all.next_only += n.next_only;
        }
        std::printf("[ measured ] %lu steps: %lu made one unit, %lu at rest on the frame the glide ends, %lu from rest"
                    " to a speed, %lu from a speed to rest\n",
                    printed(all.steps), printed(all.crawls), printed(all.ended), printed(all.rest_only),
                    printed(all.next_only));
        EXPECT_GT(all.crawls, 0u);
        EXPECT_GT(all.ended, 0u);
        EXPECT_GT(all.rest_only, 0u);
        EXPECT_GT(all.next_only, 0u);
    }

    /// Whether the glide of `glide` frames has a band, by v' from rest at 4,096 units either way,
    /// and whether the library's step from there is what the band asks: one unit toward the time
    /// where there is one, v' where there is none. `past` counts a v' of 0 from rest at 6,091,434.
    bool has_band(std::uint32_t glide, std::size_t& wrong, std::size_t& past) {
        constexpr std::int64_t goal = (std::int64_t{1000} << 32u) + 0x40000000;
        const auto             g    = catenae::detail::glide_fixed(glide);
        bool                   band = false;
        for (const std::int64_t e : {std::int64_t{4096}, std::int64_t{-4096}}) {
            const std::int64_t next     = next_speed(g, e, 0);
            std::int64_t       position = goal + e;
            std::int64_t       speed    = 0;
            std::uint32_t      gliding  = 1u;
            catenae::detail::glide_step_fixed(position, speed, gliding, goal, e, g);
            const std::int64_t crawl = e > 0 ? -1 : 1;
            wrong += gliding != 0u && position == goal + e && speed == (next == 0 ? crawl : next) ? 0u : 1u;
            band = band || next == 0;
            past += next_speed(g, e > 0 ? 6091434 : -6091434, 0) == 0 ? 1u : 0u;
        }
        return band;
    }

    // Which glides have a band, a time from rest at 2^-20 frames or more whose first speed rounds to
    // 0: those of 13,593 to 16,383 frames and of 19,222 frames and more, and no other, sigma
    // stepping at 16,384; and no band reaches past the 6,091,433 units of 2^-32 frames a glide of
    // 2^24 - 1 frames has. Every glide from 1 to 2^24; under an emulator every 997th, with the
    // glides either side of each edge.
    //
    // @relation(CAT-FEEDBACK-DELAY-027, scope=function)
    TEST(feedback_delay_fixed_step, ABandIsAtGlidesOf13593To16383AndFrom19222Frames) {
#if defined(CATENAE_TEST_EMULATED)
        constexpr std::uint32_t stride = 997u;
#else
        constexpr std::uint32_t stride = 1u;
#endif
        const auto  expected = [](std::uint32_t g) { return (g >= 13593u && g <= 16383u) || g >= 19222u; };
        std::size_t wrong = 0, past = 0, mismatched = 0, with = 0, glides = 0;
        const auto  one = [&](std::uint32_t g) {
            const bool band = has_band(g, wrong, past);
            mismatched += band == expected(g) ? 0u : 1u;
            with += band ? 1u : 0u;
            glides += 1u;
        };
        for (std::uint32_t g = 1u; g <= (1u << 24u); g += stride) {
            one(g);
        }
        for (const std::uint32_t g : {13592u, 13593u, 16383u, 16384u, 19221u, 19222u, (1u << 24u) - 1u, 1u << 24u}) {
            if ((g - 1u) % stride != 0u) {
                one(g); // an edge the stride stepped over
            }
        }
        std::printf("[ measured ] %lu glides: %lu with a band, %lu not as expected, %lu with a v' of 0 from rest at"
                    " 6,091,434 units\n",
                    printed(glides), printed(with), printed(mismatched), printed(past));
        EXPECT_EQ(wrong, 0u);
        EXPECT_EQ(mismatched, 0u);
        EXPECT_EQ(past, 0u);
    }

    /// What a crawl came to: the frame its glide ended on, the frames its point did not move on, and
    /// the frames it moved by other than 2^-32 frames toward its time before the last.
    struct crawl_end {
        std::size_t rested;
        std::size_t stood;
        std::size_t other;
    };

    /// A linear read at rest at 1,000.25 frames, its time made `units` x 2^-32 frames later, or
    /// sooner where negative, at a glide of `glide`: the stage against its model a frame at a time,
    /// and each frame's move of the point, over `cap` frames at most.
    template <typename S>
    crawl_end crawl_is_its_model(std::uint32_t glide, std::int64_t units, std::size_t cap) {
        using stage                        = feedback_delay<S, 1, delay_read::linear, dc_blocker<S, 1>, 16>;
        auto                            sp = spec<S>(1000, 0.25, 9600, glide, 0.5, 0.5, 0);
        runner<stage>                   r(made<stage>(sp));
        model<S, 1, delay_read::linear> m(settings_of(r.stage.design()), stage::design_type::least_frames);
        std::uint32_t                   seed      = 33u;
        std::size_t                     differing = 0;
        std::vector<storage_t<S>>       x(1), y(1);
        const auto                      one = [&]() {
            const double u = 0.5 * feedback_delay_support::noise(seed) * whole<S>;
            x[0] = feedback_delay_fixed_support::format<S>::saturated(static_cast<std::int64_t>(std::floor(u)));
            r.run(x.data(), y.data(), 1, 1);
            const auto want = m.run(x);
            differing += y[0] != want[0] || r.st->position != m.position() || r.st->speed != m.speed()
                                 || (r.st->gliding != 0u) != m.gliding()
                                                  ? 1u
                                                  : 0u;
        };
        for (int k = 0; k < 100; ++k) {
            one();
        }
        const std::int64_t start = r.st->position;
        const std::int64_t unit  = units > 0 ? 1 : -1;
        sp                       = sp.with_fraction(static_cast<std::uint32_t>(std::int64_t{0x40000000} + units));
        r.stage.set_design(design_of<stage>(sp));
        m.set(settings_of(r.stage.design()));
        crawl_end    out{0, 0, 0};
        std::int64_t before = start;
        while (out.rested < cap) {
            one();
            out.rested += 1u;
            const std::int64_t moved = r.st->position - before;
            before                   = r.st->position;
            if (r.st->gliding == 0u) {
                break;
            }
            out.stood += moved == 0 ? 1u : 0u;
            out.other += moved != 0 && moved != unit ? 1u : 0u;
        }
        EXPECT_EQ(differing, 0u) << "a glide of " << glide << ", " << units;
        EXPECT_EQ(r.st->gliding, 0u) << "a glide of " << glide << ", " << units;
        EXPECT_EQ(r.st->position, start + units) << "on its time";
        EXPECT_EQ(r.st->position, r.st->goal);
        return out;
    }

    // A glide from rest toward a time so near that its first speed rounds to 0 does not stand there:
    // the speed is made one unit toward the time, and the point crawls to it, 2^-32 frames a frame,
    // and ends on it. At a glide of 48,000 frames such times reach from 2^-20 frames, 4,096 x 2^-32,
    // to 12,765 x 2^-32, either way; 12,766 moved before, and still ends a frame later.
    //
    // @relation(CAT-FEEDBACK-DELAY-027, scope=function)
    TYPED_TEST(feedback_delay_fixed, AGlideFromWithinTheBandCrawlsToItsTime) {
        using sample = TypeParam;
        struct row {
            std::int64_t units;
            std::size_t  rested;
        };
        for (const row& w : {row{4096, 3u}, row{-4096, 3u}, row{12765, 8672u}, row{-12765, 8672u}, row{12766, 8673u}}) {
            const crawl_end c = crawl_is_its_model<sample>(48000u, w.units, 20000u);
            EXPECT_EQ(c.rested, w.rested) << w.units;
            EXPECT_EQ(c.stood, 1u) << w.units << ": its first frame, its speed 0";
            EXPECT_EQ(c.other, 0u) << w.units << ": 2^-32 frames a frame";
        }
    }

    // The widest band of any glide is at 2^24 - 1 frames, to 6,091,433 x 2^-32 frames, 1.42e-3 frames:
    // from its edge the point crawls to its time and ends on frame 6,087,340, 0.36 of the glide. Under
    // an emulator from 104,093 x 2^-32 frames, a sixtieth of the way.
    //
    // @relation(CAT-FEEDBACK-DELAY-027, scope=function)
    TEST(feedback_delay_fixed_crawl, AGlideOfTwoToThe24LessOneCrawlsFromItsBandsEdge) {
#if defined(CATENAE_TEST_EMULATED)
        const crawl_end c = crawl_is_its_model<q31>((1u << 24u) - 1u, 104093, 200000u);
        EXPECT_EQ(c.rested, 100000u);
#else
        const crawl_end c = crawl_is_its_model<q31>((1u << 24u) - 1u, 6091433, 7000000u);
        EXPECT_EQ(c.rested, 6087340u);
#endif
        EXPECT_EQ(c.stood, 1u);
        EXPECT_EQ(c.other, 0u);
    }

    /// What a time set just behind a crawling point came to: the frames to its rest, the farthest the
    /// point went past the time, in 2^-32 frames, the frames it stood at a speed of 0 while gliding,
    /// and the frames the stage was not its model.
    struct behind_end {
        std::size_t  rested;
        std::int64_t farthest;
        std::size_t  stopped;
        std::size_t  differing;
    };

    /// A glide of 48,000 frames over one frame, 1,000.25 to 1,001.25, run for `frames` frames and
    /// then given a time 4,096 x 2^-32 frames behind where its point is: the stage against its model
    /// a frame at a time until it rests.
    behind_end behind_a_crawling_point(std::size_t frames) {
        using stage                          = feedback_delay<q31, 1, delay_read::linear, dc_blocker<q31, 1>, 16>;
        const auto                        sp = spec<q31>(1000, 0.25, 9600, 48000, 0.5, 0.5, 0);
        runner<stage>                     r(made<stage>(sp));
        model<q31, 1, delay_read::linear> m(settings_of(r.stage.design()), stage::design_type::least_frames);
        std::uint32_t                     seed = 35u;
        behind_end                        out{0, 0, 0, 0};
        std::vector<std::int32_t>         x(1), y(1);
        const auto                        one = [&]() {
            x[0] = static_cast<std::int32_t>(std::floor(0.5 * feedback_delay_support::noise(seed) * whole<q31>));
            r.run(x.data(), y.data(), 1, 1);
            const auto want = m.run(x);
            out.differing += y[0] != want[0] || r.st->position != m.position() || r.st->speed != m.speed()
                                     || (r.st->gliding != 0u) != m.gliding()
                                                        ? 1u
                                                        : 0u;
        };
        r.stage.set_design(design_of<stage>(sp.with_frames(1001)));
        m.set(settings_of(r.stage.design()));
        for (std::size_t n = 0; n < frames; ++n) {
            one();
        }
        EXPECT_NE(r.st->gliding, 0u) << frames;
        EXPECT_GT(r.st->speed, 0) << frames << ": crawling up";
        const std::int64_t to   = r.st->position - 4096;
        const auto         word = static_cast<std::uint64_t>(to); // its frames and its fraction
        r.stage.set_design(design_of<stage>(sp.with_frames(static_cast<std::uint32_t>(word >> 32u))
                                                .with_fraction(static_cast<std::uint32_t>(word & 0xFFFFFFFFu))));
        m.set(settings_of(r.stage.design()));
        do {
            one();
            out.rested += 1u;
            out.farthest = std::max(out.farthest, r.st->position - to);
            out.stopped += r.st->gliding != 0u && r.st->speed == 0 ? 1u : 0u;
        } while (r.st->gliding != 0u && out.rested < 1000000u);
        EXPECT_EQ(r.st->gliding, 0u) << frames;
        EXPECT_EQ(r.st->position, to) << frames;
        return out;
    }

    // A glide that is running ends too. A glide of 48,000 frames over one frame ends in a crawl, its
    // point moving 2 x 2^-32 frames a frame, on frame 112,043. Given, 10, 1,000 or 3,000 frames
    // before that, a time 4,096 x 2^-32 frames behind its point, its speed falls a unit at a time as
    // the point crawls on, away from its time, and reaches 0 up to 12,760 x 2^-32 frames from it,
    // where it stood; it is made one unit toward the time, and the glide ends on it.
    //
    // @relation(CAT-FEEDBACK-DELAY-027, scope=function)
    TEST(feedback_delay_fixed_crawl, ATimeJustBehindACrawlingPointIsReached) {
        using stage        = feedback_delay<q31, 1, delay_read::linear, dc_blocker<q31, 1>, 16>;
        const auto   sp    = spec<q31>(1000, 0.25, 9600, 48000, 0.5, 0.5, 0);
        std::size_t  alone = 0;
        std::int64_t crawl = 0; // what its point moved on the last frame it was still gliding after
        {
            runner<stage>             r(made<stage>(sp));
            std::vector<std::int32_t> x(1, 0), y(1);
            r.stage.set_design(design_of<stage>(sp.with_frames(1001)));
            do {
                const std::int64_t before = r.st->position;
                r.run(x.data(), y.data(), 1, 1);
                alone += 1u;
                crawl = r.st->gliding != 0u ? r.st->position - before : crawl;
            } while (r.st->gliding != 0u && alone < 1000000u);
        }
        EXPECT_EQ(alone, 112043u);
        EXPECT_EQ(crawl, 2) << "x 2^-32 frames a frame";
        struct row {
            std::size_t  back;
            std::size_t  rested;
            std::int64_t farthest;
        };
        for (const row& w : {row{10u, 16989u, 12760}, row{1000u, 16709u, 12760}, row{3000u, 15067u, 12760}}) {
            ASSERT_GT(alone, w.back);
            const behind_end b = behind_a_crawling_point(alone - w.back);
            std::printf(
                "[ measured ] %lu frames before its rest: at rest %lu frames later, the point at most %ld x 2^-32"
                " frames past its time, its speed 0 on %lu frames\n",
                printed(w.back), printed(b.rested), static_cast<long>(b.farthest), printed(b.stopped));
            EXPECT_EQ(b.differing, 0u) << w.back;
            EXPECT_EQ(b.rested, w.rested) << w.back;
            EXPECT_EQ(b.farthest, w.farthest) << w.back;
            EXPECT_EQ(b.stopped, 1u) << w.back << ": the frame after which it turned";
        }
    }

    // A new feedback or mix ramps over ramp_frames, its value at frame k of L now + floor((goal -
    // now) k / L), the goal on the last frame; a new one during a ramp ramps from where it is.
    //
    // @relation(CAT-FEEDBACK-DELAY-028, scope=function)
    TYPED_TEST(feedback_delay_fixed, TheFeedbackAndTheMixRampByQuotientAndRemainder) {
        using sample = TypeParam;
        using stage  = feedback_delay<sample, 2, delay_read::linear, dc_blocker<sample, 2>, 8>;
        auto                                 sp = spec<sample>(40, 0.6, 100, 0, 0.3, 0.2, 97);
        runner<stage>                        r(made<stage>(sp));
        model<sample, 2, delay_read::linear> m(settings_of(r.stage.design()), stage::design_type::least_frames);
        const auto                           in   = words<sample>(2 * 4000, 5u, 0.6);
        std::size_t                          at   = 0;
        const auto                           call = [&](std::size_t frames) {
            const std::vector<storage_t<sample>> part(in.begin() + static_cast<std::ptrdiff_t>(2 * at),
                                                                                in.begin() + static_cast<std::ptrdiff_t>(2 * (at + frames)));
            std::vector<storage_t<sample>>       got(part.size());
            r.run(part.data(), got.data(), frames, 2);
            EXPECT_EQ(first_difference(got, m.run(part)), part.size()) << at;
            at += frames;
        };
        const auto redesign = [&](const feedback_delay_spec<sample>& next) {
            sp = next;
            r.stage.set_design(design_of<stage>(sp));
            m.set(settings_of(r.stage.design()));
        };
        call(300);
        redesign(sp.with_feedback(q30(-0.85)).with_mix(q30(0.9)));
        call(50);
        redesign(sp.with_feedback(q30(0.7)).with_mix(q30(0.0))); // mid-ramp, from where each is
        call(200);
        EXPECT_EQ(r.st->ramp_left, 0u);
        EXPECT_EQ(r.st->carry.fb, q30(0.7));
        EXPECT_EQ(r.st->carry.mix, 0);
        redesign(sp.with_mix(q30(1.0)).with_ramp_frames(1)); // a ramp of one frame
        call(100);
        redesign(sp.with_feedback(q30(0.1)).with_ramp_frames(0)); // none: it jumps
        call(100);
        redesign(sp.with_feedback(q30(-0.99)).with_mix(q30(0.33)).with_ramp_frames(1u << 11u));
        call(2100);
        EXPECT_EQ(r.st->carry.fb, q30(-0.99)) << "the goal on the last frame";
        EXPECT_EQ(r.st->carry.mix, q30(0.33));
    }

    // c(x) = (1 - u)(1 + u r(u)), u = x^2 in Q1.30, r's five rows in Q0.31 by Horner's rule, each
    // product rounded half up: 2^30 at 0 and 0 at 2^30 exactly, the library's gain the definition's
    // at every 2^-16 of x, within 1.31 of Q1.30's last bit of the cosine and its power within 3.01.
    //
    // @relation(CAT-FEEDBACK-DELAY-029, CAT-FEEDBACK-DELAY-TABLES-002, scope=function)
    TEST(feedback_delay_fixed_mix, TheGainIsItsDefinitionAndTheCosine) {
        const std::int32_t one = 1 << 30;
        EXPECT_EQ(catenae::detail::feedback_mix_gain_fixed(0), one);
        EXPECT_EQ(catenae::detail::feedback_mix_gain_fixed(one), 0);
        static_assert(catenae::detail::feedback_mix_gain_fixed(0) == (1 << 30), "a constant expression");
        double worst_c = 0.0, worst_p = 0.0;
        for (std::int64_t x = 0; x <= one; x += 1 << 14) {
            const auto c = catenae::detail::feedback_mix_gain_fixed(static_cast<std::int32_t>(x));
            const auto d = catenae::detail::feedback_mix_gain_fixed(static_cast<std::int32_t>(one - x));
            ASSERT_EQ(c, feedback_delay_fixed_support::mix_gain(x)) << x;
            const long double xc = static_cast<long double>(x) / one;
            worst_c              = std::max(
                worst_c, static_cast<double>(std::fabs((std::cos(1.5707963267948966192313216916L * xc) * one) - c)));
            worst_p = std::max(worst_p, std::fabs((((static_cast<double>(c) * c) + (static_cast<double>(d) * d)) / one)
                                                  - static_cast<double>(one)));
        }
        std::printf("[ measured ] c's largest error %.3f and the power's %.3f, of Q1.30's last bit\n", worst_c,
                    worst_p);
        EXPECT_LE(worst_c, 1.31);
        EXPECT_LE(worst_p, 3.01);
    }

    /// A controlled stage: its time a control of Q23.8 every frame.
    template <typename S>
    using controlled = feedback_delay<S, 2, delay_read::hermite, dc_blocker<S, 2>, 32, feedback_delay_control::frames>;

    // A control of unit::frames is Q23.8: its whole frames the read's and its 8 bits of fraction the
    // top of the read's 32, held to the least time and the longest in integers; run_held reads at the
    // last control or the design's time, the fraction's top 8 bits.
    //
    // @relation(CAT-FEEDBACK-DELAY-030, scope=function)
    TYPED_TEST(feedback_delay_fixed, ItsTimeIsAControlInQ23_8HeldToItsRange) {
        using sample = TypeParam;
        using stage  = controlled<sample>;
        static_assert(std::is_same<typename stage::control_type, std::int32_t>::value, "Q23.8");
        const auto                            s = made<stage>(spec<sample>(500, 0.25, 2000, 480, 0.6, 0.7, 64));
        runner<stage>                         r(s);
        model<sample, 2, delay_read::hermite> m(settings_of(s.design()), stage::design_type::least_frames);
        const auto                            in = words<sample>(2 * 3000, 9u, 0.5);
        std::vector<std::int32_t>             time(3000);
        std::uint32_t                         seed = 4u;
        for (std::size_t i = 0; i < time.size(); ++i) {
            seed = (seed * 1664525u) + 1013904223u;
            switch (i % 9) {
            case 0:
                time[i] = std::numeric_limits<std::int32_t>::min();
                break;
            case 1:
                time[i] = std::numeric_limits<std::int32_t>::max();
                break;
            case 2:
                time[i] = 2000 * 256 + 1; // a step past the longest
                break;
            case 3:
                time[i] = 33 * 256 - 1; // a step below the least
                break;
            default:
                time[i] = static_cast<std::int32_t>(40 * 256 + (seed % (1900u * 256u)));
            }
        }
        std::vector<storage_t<sample>> got(in.size());
        for (std::size_t at = 0; at < 3000; at += 125) {
            r.run(in.data() + (2 * at), got.data() + (2 * at), time.data() + at, 125, 2);
        }
        const auto want = m.run(in, time.data());
        EXPECT_EQ(first_difference(got, want), got.size());
        // Held: the last control, every frame.
        std::vector<storage_t<sample>>  held(2 * 200), again(2 * 200);
        const auto                      quiet = words<sample>(2 * 200, 13u, 0.25);
        runner<stage>                   a(s), b(s);
        const std::vector<std::int32_t> last(200, time.back());
        a.run(quiet.data(), held.data(), last.data(), 1, 2);
        a.run_held(quiet.data() + 2, held.data() + 2, 199, 2);
        b.run(quiet.data(), again.data(), last.data(), 200, 2);
        EXPECT_TRUE(same_bits(held, again));
        // Before any control, the design's time: 500 frames and 64 of 256.
        runner<stage>                   c(s), e(s);
        const std::vector<std::int32_t> rest(200, s.design().time());
        EXPECT_EQ(s.design().time(), (500 << 8) | 64);
        c.run_held(quiet.data(), held.data(), 200, 2);
        e.run(quiet.data(), again.data(), rest.data(), 200, 2);
        EXPECT_TRUE(same_bits(held, again));
        // A chain gives the stage its control.
        const auto                     strip = catenae::chain(s);
        auto                           mem   = std::make_unique<catenae::memory_of<decltype(strip)>>();
        std::vector<storage_t<sample>> line(s.backing_size()), through_chain(in.size());
        strip.reset(*mem, catenae::backing<stage>(line));
        EXPECT_EQ(strip.process(*mem, catenae::span<const storage_t<sample>>(in),
                                catenae::span<storage_t<sample>>(through_chain),
                                catenae::control<stage, catenae::unit::frames>(time)),
                  3000U);
        model<sample, 2, delay_read::hermite> m2(settings_of(s.design()), stage::design_type::least_frames);
        EXPECT_TRUE(same_bits(through_chain, m2.run(in, time.data())));
    }


    // --- The harness --------------------------------------------------------------------------

    template <typename Stage, typename... Signals>
    void every_check_passes(const Stage& stage, const Signals&... signals) {
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 1000, signals...));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage, 2000, signals...));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true, 64, signals...));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage, 1500, signals...));
    }

    // It meets the stage contract in fixed point, alone and in its controlled form.
    //
    // @relation(CAT-FEEDBACK-DELAY-026, CAT-FEEDBACK-DELAY-004, scope=function)
    TYPED_TEST(feedback_delay_fixed, EveryCheckPasses) {
        using sample = TypeParam;
        every_check_passes(made<feedback_delay<sample, 2>>(spec<sample>(70, 0.37, 200, 48, 0.6, 0.5, 16)));
        every_check_passes(made<feedback_delay<sample, 1, delay_read::linear, dc_blocker<sample, 1>, 8>>(
            spec<sample>(9, 0.5, 10, 0, -0.5, 0.3, 0)));
        every_check_passes(made<feedback_delay<sample, 1, delay_read::truncated, dc_blocker<sample, 1>, 4>>(
            spec<sample>(5, 0.0, 33, 7, 0.9, 1.0, 3)));
        const auto ramp = [](std::size_t i) { return static_cast<std::int32_t>(40 * 256 + (i * 977) % (1900 * 256)); };
        every_check_passes(made<controlled<sample>>(spec<sample>(500, 0.25, 2000, 480, 0.6, 0.7, 64)),
                           catenae_test::signals(ramp));
    }


    // --- The designer -------------------------------------------------------------------------

    // The glide's word is a = 1 - exp(-w t / G), w t the root of (1 + y) e^(-y) = 0.01, as a
    // mantissa in [2^31, 2^32) and a shift, within one of its last bit of the value; sigma is
    // floor(log2 G) - 4; a glide of 0 is zeros.
    //
    // @relation(CAT-FEEDBACK-DELAY-031, scope=function)
    TEST(feedback_delay_fixed_designer, TheGlidesWordIsAWithinItsLastBit) {
        const auto zero = catenae::detail::glide_fixed(0u);
        EXPECT_EQ(zero.mantissa, 0u);
        const long double          wt   = 6.63835206799381226937123940502L;
        double                     most = 0.0;
        std::size_t                off  = 0;
        std::vector<std::uint32_t> gs;
        for (std::uint32_t g = 1; g <= 4096u; ++g) {
            gs.push_back(g);
        }
        for (std::uint32_t g = 4097u; g < (1u << 24u); g += 2039u) {
            gs.push_back(g);
        }
        gs.push_back((1u << 24u) - 1u);
        gs.push_back(1u << 24u);
        gs.push_back(15269478u);
        for (const std::uint32_t g : gs) {
            const auto w = catenae::detail::glide_fixed(g);
            ASSERT_GE(w.mantissa, 0x80000000u) << g;
            ASSERT_GE(w.shift, 32) << g;
            int top = 0;
            while ((g >> static_cast<unsigned>(top + 1)) != 0u) {
                ++top;
            }
            ASSERT_EQ(w.sigma, top - 4) << g;
            const long double a     = -std::expm1(-wt / static_cast<long double>(g));
            const long double exact = std::ldexp(a, w.shift);
            const double      d     = static_cast<double>(std::fabs(exact - static_cast<long double>(w.mantissa)));
            most                    = std::max(most, d);
            off += d > 0.5 + 1e-5 ? 1u : 0u;
        }
        std::printf("[ measured ] %zu glides: the mantissa within %.4f of a 2^shift, %zu past one half\n", gs.size(),
                    most, off);
        EXPECT_LT(most, 1.0);
    }

    // The count of repeats is a bound made in integers: never under ceil(log(1e-6 (1 - f)) / log f),
    // above it by under 3e-9 of it near 1, 0 for a feedback of 0, of either sign the same.
    //
    // @relation(CAT-FEEDBACK-DELAY-032, scope=function)
    TEST(feedback_delay_fixed_designer, TheCountOfRepeatsIsNeverUnderTheCount) {
        const std::int64_t one = 1 << 30;
        EXPECT_EQ(catenae::detail::feedback_delay_repeats_fixed(0), 0u);
        std::vector<std::int64_t> fs;
        for (std::int64_t f = 1; f < one; f += one / 4096 + 7) {
            fs.push_back(f);
        }
        for (std::int64_t k = 1; k <= 64; ++k) {
            fs.push_back(one - k);
            fs.push_back(k);
        }
        std::size_t above = 0;
        double      most  = 0.0;
        for (const std::int64_t f : fs) {
            const auto n = catenae::detail::feedback_delay_repeats_fixed(static_cast<std::int32_t>(f));
            ASSERT_EQ(n, catenae::detail::feedback_delay_repeats_fixed(static_cast<std::int32_t>(-f)));
            const long double d = static_cast<long double>(one - f) / static_cast<long double>(one);
            const long double r = std::log(1e-6L * d) / std::log1p(-d);
            // A count within long double's reach of r: its relative error is far under 1e-12.
            ASSERT_GE(static_cast<long double>(n), std::ceil(r - (r * 1e-12L))) << f;
            if (static_cast<long double>(n) > std::ceil(r + (r * 1e-12L))) {
                ++above;
                most = std::max(most, static_cast<double>((static_cast<long double>(n) - r) / r));
            }
        }
        std::printf("[ measured ] %zu feedbacks: %zu above the count, by at most %.3g of it\n", fs.size(), above, most);
        EXPECT_LE(most, 3e-9);
    }


    // --- Limits -------------------------------------------------------------------------------

    /// The error's rms in dB re 1.0 of the stage in `S` against the same stage in double at the same
    /// words, noise at `level` dBFS through 331 frames and 0.37, Hermite, mix 0.5.
    template <typename S>
    double floor_of(double feedback, double level) {
        using fixed_stage  = feedback_delay<S, 1>;
        using double_stage = feedback_delay<double, 1>;
        const auto fs      = made<fixed_stage>(spec<S>(331, 0.37, 400, 0, feedback, 0.5, 0));
        const auto d       = fs.design();
        const auto ds      = made<double_stage>(
            feedback_delay_spec<double>{331, static_cast<double>(d.read().fraction) / 4294967296.0, 400, 0,
                                             static_cast<double>(d.feedback()) / 1073741824.0, 0.5, 0});
        runner<fixed_stage>  rf(fs);
        runner<double_stage> rd(ds);
        const auto           in = words<S>(24000, 1u, std::pow(10.0, level / 20.0));
        std::vector<double>  x(in.size());
        for (std::size_t i = 0; i < in.size(); ++i) {
            x[i] = static_cast<double>(in[i]) / whole<S>;
        }
        const auto          yf = through(rf, in, 1, 256);
        std::vector<double> yd(x.size());
        for (std::size_t at = 0; at < x.size(); at += 256) {
            rd.run(x.data() + at, yd.data() + at, std::min<std::size_t>(256, x.size() - at), 1);
        }
        double sum = 0.0;
        for (std::size_t i = 0; i < yd.size(); ++i) {
            const double e = (static_cast<double>(yf[i]) / whole<S>)-yd[i];
            sum += e * e;
        }
        return 10.0 * std::log10(sum / static_cast<double>(yd.size()));
    }

    // A limit: the floor against double, noise through the DC blocker's loop at a feedback of 0.9,
    // -0.9 and 0.99, the repeats' truncation amplified by the loop's noise gain.
    //
    // @relation(CAT-FEEDBACK-DELAY-033, scope=function)
    TEST(feedback_delay_fixed_limits, ItsFloorAgainstDouble) {
        struct row {
            double q15, q31, q4_27;
        };
        const double feedbacks[3] = {0.9, -0.9, 0.99};
        const row    bound[3]     = {{-85.0, -171.0, -156.5}, {-85.0, -171.0, -156.5}, {-73.0, -168.0, -145.0}};
        for (std::size_t k = 0; k < 3; ++k) {
            const double level = feedbacks[k] > 0.95 ? -30.0 : -12.0;
            const double a = floor_of<q15>(feedbacks[k], level), b = floor_of<q31>(feedbacks[k], level),
                         c = floor_of<q4_27>(feedbacks[k], level);
            std::printf("[ measured ] feedback %.2f: q15 %.1f dB, q31 %.1f dB, Q4.27 %.1f dB\n", feedbacks[k], a, b, c);
            EXPECT_LE(a, bound[k].q15);
            EXPECT_LE(b, bound[k].q31);
            EXPECT_LE(c, bound[k].q4_27);
        }
    }

    template <typename S, delay_read Read>
    bool comes_to_rest(std::uint32_t& seed, double& latest) {
        using stage     = feedback_delay<S, 1, Read>;
        const auto next = [&seed](std::uint32_t n) {
            seed = (seed * 1664525u) + 1013904223u;
            return (seed >> 8) % n;
        };
        const std::uint32_t frames = 33u + next(368u);
        const double        size   = 1.0 - std::pow(2.0, -1.0 - (4.0 * next(1001u) / 1000.0));
        const double        fb     = next(2u) == 0u ? size : -size;
        const double        mix    = next(1001u) / 1000.0;
        const double        level  = -40.0 + (37.0 * next(1001u) / 1000.0);
        const auto          s = made<stage>(spec<S>(frames, next(1u << 20u) / 1048576.0, frames + 1, 0, fb, mix, 0));
        runner<stage>       r(s);
        const auto          burst = words<S>(500, seed, std::pow(10.0, level / 20.0));
        std::vector<storage_t<S>> out(1024), zeros(1024, 0);
        r.run(burst.data(), out.data(), 500, 1);
        const auto at_rest = [&r]() {
            return std::all_of(r.line.begin(), r.line.end(), [](storage_t<S> v) { return v == 0; })
                   && r.st->loop.x1[0] == 0 && r.st->loop.y1[0] == 0;
        };
        const std::size_t tail = s.tail_frames();
        std::size_t       n    = 0;
        while (!at_rest() && n < tail) {
            r.run(zeros.data(), out.data(), 1024, 1);
            n += 1024;
        }
        latest = std::max(latest, static_cast<double>(n) / static_cast<double>(tail));
        return at_rest();
    }

    // A limit: with the repeats truncated toward zero the line and the DC blocker come to rest after
    // the input stops, measured over 150 settings, within their tail_frames().
    //
    // @relation(CAT-FEEDBACK-DELAY-034, scope=function)
    TEST(feedback_delay_fixed_limits, TheLineComesToRestAfterItsInputStops) {
        std::uint32_t seed   = 5u;
        double        latest = 0.0;
        std::size_t   rested = 0;
        for (int i = 0; i < 50; ++i) {
            rested += comes_to_rest<q15, delay_read::hermite>(seed, latest) ? 1u : 0u;
            rested += comes_to_rest<q31, delay_read::linear>(seed, latest) ? 1u : 0u;
            rested += comes_to_rest<q4_27, delay_read::truncated>(seed, latest) ? 1u : 0u;
        }
        std::printf("[ measured ] %zu of 150 at rest, the latest at %.3f of its tail_frames()\n", rested, latest);
        EXPECT_EQ(rested, 150u);
    }

    /// The fixed glide against double's at the same G and jump: the frames each comes within 1 %, the
    /// frames each ends on, and the largest difference of the read points, in frames.
    template <typename S>
    void glide_follows_double(std::uint32_t glide, std::uint32_t from, std::uint32_t to) {
        using fixed_stage  = feedback_delay<S, 1>;
        using double_stage = feedback_delay<double, 1>;
        runner<fixed_stage>  rf(made<fixed_stage>(spec<S>(from, 0.0, 10000, glide, 0.0, 0.0, 0)));
        runner<double_stage> rd(made<double_stage>(feedback_delay_spec<double>{from, 0.0, 10000, glide, 0.0, 0.0, 0}));
        rf.stage.set_design(design_of<fixed_stage>(spec<S>(to, 0.0, 10000, glide, 0.0, 0.0, 0)));
        rd.stage.set_design(
            *double_stage::design_type::from_spec(feedback_delay_spec<double>{to, 0.0, 10000, glide, 0.0, 0.0, 0}));
        const long double jump     = static_cast<long double>(to) - from;
        std::size_t       within_f = 0, within_d = 0, end_f = 0, end_d = 0;
        long double       most = 0.0L;
        storage_t<S>      x = 0, y = 0;
        double            xd = 0.0, yd = 0.0;
        for (std::size_t n = 1; n <= 8u * glide + 200u; ++n) {
            rf.run(&x, &y, 1, 1);
            rd.run(&xd, &yd, 1, 1);
            const long double pf = rf.position(), pd = rd.position();
            most = std::max(most, std::fabs(pf - pd));
            if (within_f == 0 && std::fabs(pf - to) <= 0.01L * std::fabs(jump)) {
                within_f = n;
            }
            if (within_d == 0 && std::fabs(pd - to) <= 0.01L * std::fabs(jump)) {
                within_d = n;
            }
            if (end_f == 0 && rf.st->gliding == 0u) {
                end_f = n;
            }
            if (end_d == 0 && rd.st->gliding == 0u) {
                end_d = n;
            }
            ASSERT_FALSE(jump > 0 ? pf > to : pf < to) << "no overshoot";
        }
        std::printf("[ measured ] glide %u, %u to %u: 1 %% on %zu and %zu, ends on %zu and %zu, apart by %.3g frames\n",
                    static_cast<unsigned>(glide), static_cast<unsigned>(from), static_cast<unsigned>(to), within_f,
                    within_d, end_f, end_d, static_cast<double>(most));
        EXPECT_EQ(within_f, within_d);
        EXPECT_LE(end_f, end_d + 1u);
        EXPECT_GE(static_cast<double>(end_f), 0.99 * static_cast<double>(end_d));
        EXPECT_LE(static_cast<double>(most), 2e-6);
    }

    // A limit: the glide in integers against double's, the frame each comes within 1 % the same, its
    // end on double's frame, the frame after it or up to 1 % sooner, the read points within 2e-6
    // frames, no overshoot. A glide of 480 frames from 4,900 to 5,000 ends the frame after double's.
    //
    // @relation(CAT-FEEDBACK-DELAY-035, scope=function)
    TEST(feedback_delay_fixed_limits, AGlideFollowsDoublesWithinItsBound) {
        glide_follows_double<q31>(1u, 900u, 100u);
        glide_follows_double<q15>(20u, 100u, 900u);
        glide_follows_double<q4_27>(480u, 3000u, 2000u);
        glide_follows_double<q31>(4800u, 4800u, 9600u);
        glide_follows_double<q31>(480u, 4900u, 5000u);
    }

    /// What a long glide measured against double's: the frames each came within 1 % of its jump on,
    /// the frames each ended on, the largest distance between the two read points, in frames,
    /// whether the fixed one passed its time, and what the fixed point moved a frame, in 2^-32
    /// frames, over the last call it was still gliding after, or 0 where that call's frames did not
    /// each move it the same.
    struct against_double {
        std::size_t  within_fixed, within_double, end_fixed, end_double;
        double       apart;
        bool         overshot;
        std::int64_t crawl;
    };

    /// What a point moved a frame, in 2^-32 frames, over a call of `call` frames, either way: the
    /// whole number of units where the call's move is that many a frame exactly, else 0.
    std::int64_t units_a_frame(std::int64_t before, std::int64_t after, std::size_t call) {
        const std::int64_t moved = after < before ? before - after : after - before;
        const auto         each  = static_cast<std::int64_t>(call);
        return moved % each == 0 ? moved / each : 0;
    }

    /// The frame `n` where it is the first on which a point `p` is within 1 % of `jump` of `to`, else `first`.
    std::size_t first_within(std::size_t first, std::size_t n, long double p, long double to, long double jump) {
        return first == 0 && std::fabs(p - to) <= 0.01L * std::fabs(jump) ? n : first;
    }

    /// How much sooner the fixed glide ended than double's, as a fraction of double's frames: below
    /// 0 where it ended later.
    double sooner(const against_double& a) {
        return (static_cast<double>(a.end_double) - static_cast<double>(a.end_fixed))
               / static_cast<double>(a.end_double);
    }

    /// The q31 glide against double's at the same G, from `from` frames to `to` frames and `units` x
    /// 2^-32 frames more, the points read after every `call` frames.
    against_double long_glide_against_double(std::uint32_t glide, std::uint32_t from, std::uint32_t to,
                                             std::uint32_t units, std::size_t call) {
        using fixed_stage         = feedback_delay<q31, 1>;
        using double_stage        = feedback_delay<double, 1>;
        const double         part = std::ldexp(static_cast<double>(units), -32);
        runner<fixed_stage>  rf(made<fixed_stage>(spec<q31>(from, 0.0, 10000, glide, 0.0, 0.0, 0)));
        runner<double_stage> rd(made<double_stage>(feedback_delay_spec<double>{from, 0.0, 10000, glide, 0.0, 0.0, 0}));
        rf.stage.set_design(design_of<fixed_stage>(spec<q31>(to, part, 10000, glide, 0.0, 0.0, 0)));
        rd.stage.set_design(
            *double_stage::design_type::from_spec(feedback_delay_spec<double>{to, part, 10000, glide, 0.0, 0.0, 0}));
        const long double         goal = static_cast<long double>(to) + static_cast<long double>(part);
        const long double         jump = goal - from;
        against_double            out{0, 0, 0, 0, 0.0, false, 0};
        long double               most = 0.0L;
        std::vector<std::int32_t> x(call, 0), y(call);
        std::vector<double>       xd(call, 0.0), yd(call);
        for (std::size_t n = call; n <= 6u * std::size_t{glide} && (out.end_fixed == 0 || out.end_double == 0);
             n += call) {
            const std::int64_t before = rf.st->position;
            rf.run(x.data(), y.data(), call, 1);
            rd.run(xd.data(), yd.data(), call, 1);
            out.crawl            = rf.st->gliding != 0u ? units_a_frame(before, rf.st->position, call) : out.crawl;
            const long double pf = rf.position(), pd = rd.position();
            most              = std::max(most, std::fabs(pf - pd));
            out.within_fixed  = first_within(out.within_fixed, n, pf, goal, jump);
            out.within_double = first_within(out.within_double, n, pd, goal, jump);
            out.end_fixed     = out.end_fixed == 0 && rf.st->gliding == 0u ? n : out.end_fixed;
            out.end_double    = out.end_double == 0 && rd.st->gliding == 0u ? n : out.end_double;
            out.overshot      = out.overshot || (jump > 0 ? pf > goal : pf < goal);
        }
        out.apart = static_cast<double>(most);
        std::printf(
            "[ measured ] glide %u, %u to %u and %u units: 1 %% on %lu and %lu, ends on %lu and %lu, %.3f %% sooner,"
            " apart by %.3g frames, its last frames %d x 2^-32 frames a frame\n",
            static_cast<unsigned>(glide), static_cast<unsigned>(from), static_cast<unsigned>(to),
            static_cast<unsigned>(units), printed(out.within_fixed), printed(out.within_double), printed(out.end_fixed),
            printed(out.end_double), 100.0 * sooner(out), out.apart, static_cast<int>(out.crawl));
        return out;
    }

    // A limit: past the glides and jumps the bound above was measured at, a fixed glide rests on
    // another frame than double's, sooner or later. In every format the point's step is the speed
    // rounded away from zero to 2^-32 frames, so a long glide ends in a crawl of whole units a
    // frame, double's too; in fixed point the step's change of speed rounds to 0 wherever twice the
    // speed and the pull are under 0.5 / a of the speed's word, and the speed stands where it is.
    // Nearing its time it stands above double's: a glide of 480,000 frames over one frame keeps 2 x
    // 2^-32 frames a frame and rests 2.8 % sooner; one of 2^24 frames over 4,800, its points read
    // every 64 frames, keeps 1 and rests 0.7 % sooner, and one of 2^24 - 1, a sigma lower, keeps 2
    // and rests 2.0 % sooner, 2.3e-4 frames from double's point. Leaving rest toward a time very
    // near it stands below what double's rises to: a glide of 48,000 frames over 28,772 x 2^-32
    // frames moves 1 x 2^-32 frames a frame throughout and rests 53 % later. Under an emulator the
    // first, one way, and the last: the others are 47 million frames in each format.
    //
    // @relation(CAT-FEEDBACK-DELAY-037, scope=function)
    TEST(feedback_delay_fixed_limits, ALongGlidePartsFromDoubles) {
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<std::pair<std::uint32_t, std::uint32_t>> jumps = {{1000u, 1001u}};
#else
        const std::vector<std::pair<std::uint32_t, std::uint32_t>> jumps = {{1000u, 1001u}, {1001u, 1000u}};
#endif
        for (const auto& jump : jumps) {
            const against_double a = long_glide_against_double(480000u, jump.first, jump.second, 0u, 1);
            ASSERT_NE(a.end_fixed, 0u);
            ASSERT_NE(a.end_double, 0u);
            EXPECT_EQ(a.end_fixed, 960448u);
            EXPECT_GE(sooner(a), 0.027);
            EXPECT_LE(sooner(a), 0.028);
            EXPECT_LE(a.within_fixed, a.within_double);
            EXPECT_LE(a.within_double - a.within_fixed, 1u);
            EXPECT_LE(a.apart, 7.5e-6);
            EXPECT_FALSE(a.overshot);
            EXPECT_EQ(a.crawl, 2);
        }
        const against_double near = long_glide_against_double(48000u, 1000u, 1000u, 28772u, 1);
        ASSERT_NE(near.end_fixed, 0u);
        ASSERT_NE(near.end_double, 0u);
        EXPECT_EQ(near.end_fixed, 24679u);
        EXPECT_LE(sooner(near), -0.52);
        EXPECT_GE(sooner(near), -0.53);
        EXPECT_FALSE(near.overshot);
        EXPECT_EQ(near.crawl, 1);
#if !defined(CATENAE_TEST_EMULATED)
        const against_double b = long_glide_against_double(1u << 24u, 4800u, 9600u, 0u, 64);
        ASSERT_NE(b.end_fixed, 0u);
        ASSERT_NE(b.end_double, 0u);
        EXPECT_GE(sooner(b), 0.007);
        EXPECT_LE(sooner(b), 0.008);
        EXPECT_GT(b.apart, 1e-4);
        EXPECT_LE(b.apart, 1.1e-4);
        EXPECT_FALSE(b.overshot);
        EXPECT_EQ(b.crawl, 1);
        const against_double c = long_glide_against_double((1u << 24u) - 1u, 4800u, 9600u, 0u, 64);
        ASSERT_NE(c.end_fixed, 0u);
        ASSERT_NE(c.end_double, 0u);
        EXPECT_GE(sooner(c), 0.020);
        EXPECT_LE(sooner(c), 0.021);
        EXPECT_GT(c.apart, 2.2e-4);
        EXPECT_LE(c.apart, 2.3e-4);
        EXPECT_FALSE(c.overshot);
        EXPECT_EQ(c.crawl, 2);
#endif
    }

} // namespace
