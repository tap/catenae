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
    /// and its speed the new speed held to 2^61.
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
        const bool error_held = e == (fits(whole) ? static_cast<std::int64_t>(whole.lo) : bottom);
        const bool stepped    = gliding != 0u
                                    ? position == corner_point(g.sigma, p, v) && speed == std::clamp(n, -most, most)
                                    : position == goal && speed == 0;
        return error_held && fits(sum) && fits(next) && stepped;
    }

    // The step at its corners: a speed of 2^61 either way, a point at either end of its word or
    // beside it, a time from 0 to 2^31 - 3 frames, at glides of every sigma. The error is the
    // difference held to int64; 2 v + a e and the new speed, formed in 128 bits, are inside int64
    // before anything holds them; the step's point is the point moved by the speed, rounded away
    // from zero and at most 2^31 frames less the last bit of its scale, and held to its word, and
    // its speed the new speed held to 2^61.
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
        EXPECT_EQ(wrong, 0u);
        EXPECT_EQ(steps, 82u * 7u * 4u * 7u);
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
        EXPECT_LE(end_f, end_d);
        EXPECT_GE(static_cast<double>(end_f), 0.99 * static_cast<double>(end_d));
        EXPECT_LE(static_cast<double>(most), 2e-6);
    }

    // A limit: the glide in integers against double's, the frame each comes within 1 % the same, its
    // end on double's frame or up to 1 % sooner, the read points within 2e-6 frames, no overshoot.
    //
    // @relation(CAT-FEEDBACK-DELAY-035, scope=function)
    TEST(feedback_delay_fixed_limits, AGlideFollowsDoublesWithinItsBound) {
        glide_follows_double<q31>(1u, 900u, 100u);
        glide_follows_double<q15>(20u, 100u, 900u);
        glide_follows_double<q4_27>(480u, 3000u, 2000u);
        glide_follows_double<q31>(4800u, 4800u, 9600u);
    }

} // namespace
