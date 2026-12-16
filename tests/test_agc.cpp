/// @file test_agc.cpp
/// @brief agc's contract (include/catenae/agc.h): its equations against a model written again from
/// its requirements, its rests, its times, its weighting, and its limits.
//
// Copyright 2026 Timothy Place
//
// The rows that pin equations run at short times, in thousands of frames, on every leg. The rows
// that pin the microphone's numbers need its times and up to a few million frames: they are the
// hosted legs' (CATENAE_TEST_EMULATED), as the converters' long rows are.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/agc.h"
#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/config.h"
#include "catenae/gain.h"
#include "catenae/loudness_design.h"
#include "catenae/loudness_meter.h"
#include "catenae/mix.h"
#include "catenae/one_to_one.h"
#include "catenae/table_view.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "leveling.h"

namespace {

    /// A 1:1 stage that copies its input and returns one frame fewer than it read: its count
    /// breaks its own contract, so that a leveler weighted by it can be seen to check.
    template <std::size_t Ch>
    class short_writer : public catenae::one_to_one_immediate {
      public:
        using input_port                    = catenae::port<float, Ch>;
        using output_port                   = catenae::port<float, Ch>;
        static constexpr bool is_in_place   = true;
        static constexpr bool rests_at_zero = true;

        struct state {};

        using workspace = catenae::no_workspace;

        std::size_t run(state&, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
            for (std::size_t i = 0; i < in.size(); ++i) {
                out[i] = in[i];
            }
            const std::size_t frames = in.size() / Ch;
            return frames == 0 ? 0 : frames - 1;
        }
    };

    /// A 1:1 stage, channel c times level c of a table it holds by view: a weighting that says
    /// it holds one.
    template <std::size_t Ch>
    class viewing_gain : public catenae::one_to_one_immediate {
      public:
        using input_port                    = catenae::port<float, Ch>;
        using output_port                   = catenae::port<float, Ch>;
        static constexpr bool is_in_place   = true;
        static constexpr bool rests_at_zero = true;

        struct state {};

        using workspace = catenae::no_workspace;

        explicit constexpr viewing_gain(catenae::table_view<float, Ch> levels) noexcept
        : m_levels(levels) {}

        std::size_t run(state&, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
            for (std::size_t i = 0; i < in.size(); ++i) {
                out[i] = in[i] * m_levels[i % Ch];
            }
            return in.size() / Ch;
        }

      private:
        catenae::table_view<float, Ch> m_levels;
    };

} // namespace


namespace catenae {

    template <std::size_t Ch>
    struct is_stage<short_writer<Ch>> : std::true_type {};

    template <std::size_t Ch>
    struct is_stage<viewing_gain<Ch>> : std::true_type {};

    template <std::size_t Ch>
    struct holds_view<viewing_gain<Ch>> : std::true_type {};

} // namespace catenae


namespace {

    template <typename T>
    class agc_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(agc_formats, formats, ); // the empty name generator: Clang asks for the third argument

    /// The limits' rows: the method's, so they stand in every format, and run in q31 beside float
    /// and double.
    template <typename T>
    class agc_limits : public ::testing::Test {};

    using limit_formats = ::testing::Types<float, double, catenae::q31>;
    TYPED_TEST_SUITE(agc_limits, limit_formats, );

    using catenae::agc_spec;

    constexpr double k_db   = 8.6858896380650365530225783783321;                  // 20 / ln 10: nepers to dB
    constexpr double k_bit  = 6.0205999132796239042747778944899;                  // 20 log10 2: a bit in dB
    constexpr double k_rest = 5.42101086242752217003726400434970855712890625e-20; // 2^-64
    constexpr double k_pi   = 3.14159265358979323846;

    double amp(double db) {
        return std::pow(10.0, db / 20.0);
    }

    template <typename T>
    using word_of = catenae::storage_t<T>;

    /// A value in full scales as T's word: itself in float and double; in q31 rounded to nearest
    /// and saturated.
    template <typename T>
    word_of<T> to(double v) {
        if constexpr (std::is_floating_point<T>::value) {
            return static_cast<T>(v);
        }
        else {
            const double scaled = std::nearbyint(std::ldexp(v, catenae::format_traits<T>::fraction_bits));
            const double hi     = static_cast<double>(std::numeric_limits<word_of<T>>::max());
            const double lo     = static_cast<double>(std::numeric_limits<word_of<T>>::min());
            return static_cast<word_of<T>>(std::min(std::max(scaled, lo), hi));
        }
    }

    /// The times the equations' rows run at.
    constexpr agc_spec short_times() {
        return agc_spec{}
            .with_target_db(-20.0)
            .with_max_gain_db(24.0)
            .with_min_gain_db(-12.0)
            .with_gate_db(-50.0)
            .with_integration_frames(96.0)
            .with_gate_frames(16.0)
            .with_attack_frames(192.0)
            .with_release_frames(1920.0);
    }

#ifndef CATENAE_TEST_EMULATED // its tests are the hosted legs'
    /// The microphone's: integration 9600 frames, gate 480, attack 12000, release 150000.
    constexpr agc_spec microphone() {
        return short_times()
            .with_integration_frames(9600.0)
            .with_gate_frames(480.0)
            .with_attack_frames(12000.0)
            .with_release_frames(150000.0);
    }
#endif

    template <typename T>
    bool same_bits(T a, T b) {
        return std::memcmp(&a, &b, sizeof a) == 0;
    }

    /// Whether a value is subnormal, by its bits: a thread that flushes subnormals answers a
    /// comparison as if it were 0.
    template <typename T>
    bool subnormal(T x) {
        using fields = catenae::ieee_fields<T>;
        typename fields::bits b;
        std::memcpy(&b, &x, sizeof b);
        return (b & fields::exponent) == 0 && (b & fields::magnitude) != 0;
    }

    /// The requirements' equations, CAT-AGC-001 to 006 and 009, written again.
    template <typename T, std::size_t Ch>
    struct model {
        catenae::agc_numbers<T, Ch> n;
        T                           q     = T{0};
        T                           m     = T{0};
        T                           g     = T{0};
        T                           e     = T{0};
        T                           a     = T{1};
        std::size_t                 moved = 0;

        /// One frame's detection, `w` the frame the level is taken of.
        void detect(const T* w) {
            T p = T{0};
            for (std::size_t c = 0; c < Ch; ++c) {
                p += n.weights[c] * (w[c] * w[c]);
            }
            if (!std::isfinite(p)) {
                return;
            }
            const T rest = static_cast<T>(k_rest);
            q            = q + n.gate_step * (p - q);
            if (q < rest) {
                q = T{0};
            }
            m = m + n.mean_step * (p - m);
            if (m < rest) {
                m = T{0};
            }
            if (!(q >= n.gate && m >= n.gate)) {
                return;
            }
            ++moved;
            T d = n.target - T(0.5) * std::log(m);
            if (d < n.min_gain) {
                d = n.min_gain;
            }
            if (d > n.max_gain) {
                d = n.max_gain;
            }
            const T c = d < g ? n.attack_step : n.release_step;
            const T y = c * (d - g) - e;
            const T t = g + y;
            if (std::min(g, d) <= t && t <= std::max(g, d)) {
                e = (t - g) - y;
                g = t;
            }
            else {
                e = T{0};
                if ((d < g && t < d) || (d > g && t > d)) {
                    g = d;
                }
            }
            if (std::fabs(g) < rest) {
                g = T{0};
                e = T{0};
            }
            a = std::exp(g);
        }
    };

    /// The model's values against a state's, bit for bit.
    template <typename T, std::size_t Ch, typename State>
    ::testing::AssertionResult state_is_model(const State& st, const model<T, Ch>& md) {
        if (same_bits(st.envelope, md.q) && same_bits(st.mean, md.m) && same_bits(st.gain, md.g)
            && same_bits(st.carry, md.e) && same_bits(st.applied, md.a)) {
            return ::testing::AssertionSuccess();
        }
        return ::testing::AssertionFailure() << "state (" << st.envelope << ", " << st.mean << ", " << st.gain << ", "
                                             << st.carry << ", " << st.applied << ") against the model's (" << md.q
                                             << ", " << md.m << ", " << md.g << ", " << md.e << ", " << md.a << ")";
    }

    /// Deterministic noise every compiler draws alike: uniform by the harness's xorshift, and a
    /// normal deviate as the sum of twelve uniforms less six.
    class noise {
      public:
        explicit noise(std::uint32_t seed)
        : m_signal(seed) {}

        /// In [0, 1).
        double unit() {
            return 0.5 * (m_signal.next<double>() + 1.0);
        }

        /// Unit power, uniform.
        double white() {
            return 1.7320508075688772 * m_signal.next<double>();
        }

        /// Mean 0, standard deviation 1, near enough.
        double normal() {
            double s = 0.0;
            for (int i = 0; i < 12; ++i) {
                s += unit();
            }
            return s - 6.0;
        }

      private:
        catenae_test::signal m_signal;
    };

    /// Bursts of noise at each level in turn, `length` frames each, `gap` frames of silence after
    /// each, every channel its own noise.
    template <typename T>
    std::vector<T> bursts(std::size_t ch, std::initializer_list<double> levels_db, std::size_t length, std::size_t gap,
                          std::uint32_t seed) {
        noise          s(seed);
        std::vector<T> x;
        for (const double db : levels_db) {
            for (std::size_t i = 0; i < length * ch; ++i) {
                x.push_back(static_cast<T>(amp(db) * s.white()));
            }
            x.insert(x.end(), gap * ch, T{0});
        }
        return x;
    }

    /// A square wave of `frames` frames at `db`, every channel alike: a constant power.
    template <typename T>
    std::vector<word_of<T>> square(std::size_t ch, std::size_t frames, double db) {
        std::vector<word_of<T>> x(frames * ch);
        const word_of<T>        a = to<T>(amp(db));
        for (std::size_t f = 0; f < frames; ++f) {
            for (std::size_t c = 0; c < ch; ++c) {
                x[f * ch + c] = (f & 1u) != 0 ? a : -a;
            }
        }
        return x;
    }

    /// A stage with its memory, reset over garbage.
    template <typename Stage>
    struct running {
        using value_type                      = typename catenae::stage_traits<Stage>::input_port::value_type;
        static constexpr std::size_t channels = catenae::stage_traits<Stage>::input_port::values_per_frame;

        Stage                     stage;
        typename Stage::state     st;
        typename Stage::workspace ws;

        explicit running(const Stage& s)
        : stage(s) {
            std::memset(&st, 0xA5, sizeof st);
            std::memset(&ws, 0x5A, sizeof ws);
            catenae::stage_traits<Stage>::reset(stage, st);
        }

        /// Runs `frames` frames from `in` to `out`.
        std::size_t run(const value_type* in, value_type* out, std::size_t frames) {
            return stage.run(st, ws, catenae::span<const value_type>(in, frames * channels),
                             catenae::span<value_type>(out, frames * channels));
        }

        /// Runs all of `x` in calls of `call` frames, in place.
        void run_all(std::vector<value_type>& x, std::size_t call) {
            const std::size_t frames = x.size() / channels;
            for (std::size_t at = 0; at < frames; at += call) {
                const std::size_t n = std::min(call, frames - at);
                run(x.data() + at * channels, x.data() + at * channels, n);
            }
        }

        /// The gain in dB: nepers in float and double, bits as Q7.24 in fixed point.
        double gain_db() const {
            if constexpr (std::is_floating_point<value_type>::value) {
                return static_cast<double>(st.gain) * k_db;
            }
            else {
                return std::ldexp(static_cast<double>(st.gain), -24) * k_bit;
            }
        }
    };

    template <typename T>
    catenae::biquad<T, 2, 2> k_weighting_stereo() {
        return catenae::biquad<T, 2, 2>{*catenae::k_weighting_design<T>::from_spec(catenae::loudness_spec{48000.0})};
    }

    // ---- The equations ----

    // @relation(CAT-AGC-001, CAT-AGC-002, CAT-AGC-003, CAT-AGC-005, CAT-AGC-006, CAT-AGC-009, scope=function)
    TYPED_TEST(agc_formats, TheStageIsItsEquations) {
        using sample     = TypeParam;
        using stage_t    = catenae::agc<sample, 2>;
        const auto stage = stage_t::from_spec(short_times(), {1.0, 0.5});
        ASSERT_TRUE(stage.has_value());
        const std::vector<sample> x =
            bursts<sample>(2, {-70.0, -55.0, -47.0, -30.0, -10.0, 0.0, -35.0, -80.0, -20.0, 6.0, -44.0}, 700, 300, 1);
        const std::size_t frames = x.size() / 2;
        for (const bool in_place : {false, true}) {
            running<stage_t>    r(*stage);
            model<sample, 2>    md{stage->design().numbers()};
            std::vector<sample> y  = in_place ? x : std::vector<sample>(x.size(), sample{0});
            std::size_t         at = 0;
            for (const std::size_t n : catenae_test::splits(frames, 300, 9)) {
                ASSERT_EQ(r.run((in_place ? y.data() : x.data()) + at * 2, y.data() + at * 2, n), n);
                for (std::size_t f = at; f < at + n; ++f) {
                    md.detect(x.data() + f * 2);
                    for (std::size_t c = 0; c < 2; ++c) {
                        ASSERT_TRUE(same_bits(y[f * 2 + c], x[f * 2 + c] * md.a)) << "frame " << f << " channel " << c;
                    }
                }
                ASSERT_TRUE(state_is_model(r.st, md)) << "after frame " << at + n;
                at += n;
            }
            // The gain moved on some frames and held on others, each of both signs of a step.
            EXPECT_GT(md.moved, frames / 4);
            EXPECT_LT(md.moved, frames);
        }
    }

    /// The generic harness over one stage.
    template <typename Stage>
    void harness_holds(const Stage& stage) {
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage));
    }

    // @relation(CAT-AGC-011, CAT-AGC-013, scope=function)
    TYPED_TEST(agc_formats, TheHarnessHolds) {
        using sample     = TypeParam;
        const auto plain = catenae::agc<sample, 2>::from_spec(short_times(), {1.0, 0.5});
        ASSERT_TRUE(plain.has_value());
        harness_holds(*plain);
        using bq              = catenae::biquad<sample, 2, 2>;
        const auto one        = catenae::agc<sample, 2, bq, 1>::from_spec(short_times(), k_weighting_stereo<sample>());
        const auto seven      = catenae::agc<sample, 2, bq, 7>::from_spec(short_times(), k_weighting_stereo<sample>());
        const auto sixty_four = catenae::agc<sample, 2, bq>::from_spec(short_times(), k_weighting_stereo<sample>());
        ASSERT_TRUE(one.has_value() && seven.has_value() && sixty_four.has_value());
        harness_holds(*one);
        harness_holds(*seven);
        harness_holds(*sixty_four);
    }

    /// The output of `stage` over `x` in calls of the sizes `seed` draws, in place or not.
    template <typename Stage, typename T>
    std::vector<T> output_of(const Stage& stage, const std::vector<T>& x, std::uint32_t seed, bool in_place) {
        constexpr std::size_t ch = running<Stage>::channels;
        running<Stage>        r(stage);
        std::vector<T>        y  = in_place ? x : std::vector<T>(x.size(), T{0});
        std::size_t           at = 0;
        for (const std::size_t n : catenae_test::splits(x.size() / ch, 211, seed)) {
            r.run((in_place ? y.data() : x.data()) + at * ch, y.data() + at * ch, n);
            at += n;
        }
        return y;
    }

    // @relation(CAT-AGC-011, scope=function)
    TYPED_TEST(agc_formats, AnyDivisionIntoCallsAtAnyBlockInPlaceOrNot) {
        using sample                    = TypeParam;
        using bq                        = catenae::biquad<sample, 2, 2>;
        const std::vector<sample> x     = bursts<sample>(2, {-30.0, -60.0, -15.0, -45.0, -5.0}, 900, 200, 3);
        const auto                whole = output_of(
            *catenae::agc<sample, 2, bq>::from_spec(short_times(), k_weighting_stereo<sample>()), x, 1, false);
        for (const bool in_place : {false, true}) {
            for (std::uint32_t seed = 2; seed < 6; ++seed) {
                EXPECT_TRUE(catenae_test::bit_equal(
                    output_of(*catenae::agc<sample, 2, bq, 1>::from_spec(short_times(), k_weighting_stereo<sample>()),
                              x, seed, in_place),
                    whole));
                EXPECT_TRUE(catenae_test::bit_equal(
                    output_of(*catenae::agc<sample, 2, bq, 7>::from_spec(short_times(), k_weighting_stereo<sample>()),
                              x, seed, in_place),
                    whole));
                EXPECT_TRUE(catenae_test::bit_equal(
                    output_of(*catenae::agc<sample, 2, bq>::from_spec(short_times(), k_weighting_stereo<sample>()), x,
                              seed, in_place),
                    whole));
            }
        }
        const auto plain = *catenae::agc<sample, 2>::from_spec(short_times());
        const auto alone = output_of(plain, x, 1, false);
        for (std::uint32_t seed = 2; seed < 6; ++seed) {
            EXPECT_TRUE(catenae_test::bit_equal(output_of(plain, x, seed, true), alone));
            EXPECT_TRUE(catenae_test::bit_equal(
                output_of(catenae::agc<sample, 2, catenae::unweighted, 3>(plain.design()), x, seed, false), alone));
        }
    }

    // @relation(CAT-AGC-013, scope=function)
    TYPED_TEST(agc_formats, ResetIsRest) {
        using sample     = TypeParam;
        using bq         = catenae::biquad<sample, 2, 2>;
        using stage_t    = catenae::agc<sample, 2, bq>;
        const auto stage = stage_t::from_spec(short_times(), k_weighting_stereo<sample>());
        ASSERT_TRUE(stage.has_value());
        for (const int fill : {0x00, 0xA5, 0xFF}) {
            typename stage_t::state st;
            std::memset(&st, fill, sizeof st);
            stage->reset(st);
            EXPECT_TRUE(same_bits(st.envelope, sample{0}));
            EXPECT_TRUE(same_bits(st.mean, sample{0}));
            EXPECT_TRUE(same_bits(st.gain, sample{0}));
            EXPECT_TRUE(same_bits(st.carry, sample{0}));
            EXPECT_TRUE(same_bits(st.applied, sample{1}));
            typename catenae::stage_traits<bq>::state own;
            std::memset(&own, fill ^ 0x3C, sizeof own);
            catenae::stage_traits<bq>::reset(stage->weighting(), own);
            EXPECT_EQ(std::memcmp(&own, &st.weighting, sizeof own), 0) << fill;
        }
    }

    /// A design from a table: means whose steps are 1, so that each is the frame's power.
    template <typename T>
    catenae::agc_numbers<T, 1> instant(T gate, T mean_step = T{1}, T gate_step = T{1}) {
        return {T{0}, gate, T{1}, T{-1}, mean_step, gate_step, T{1}, T{1}, {T{1}}};
    }

    /// Whether one frame of `x` from reset moves the gain of a mono stage of `numbers`.
    template <typename T>
    bool moves(const catenae::agc_numbers<T, 1>& numbers, T x) {
        running<catenae::agc<T, 1>> r(catenae::agc<T, 1>(catenae::agc_design<T, 1>::from_table(numbers)));
        T                           y = T{0};
        r.run(&x, &y, 1);
        return !same_bits(r.st.gain, T{0});
    }

    // @relation(CAT-AGC-004, scope=function)
    TYPED_TEST(agc_formats, TheGainMovesAtTheGateAndAboveIt) {
        using sample       = TypeParam;
        const sample half  = sample(0.5); // its power is 0.25 exactly
        const sample at    = sample(0.25);
        const sample above = std::nextafter(at, sample{1});
        const sample below = std::nextafter(at, sample{0});
        EXPECT_TRUE(moves(instant(at), half)) << "the power at the gate";
        EXPECT_TRUE(moves(instant(below), half)) << "the power one ulp above the gate";
        EXPECT_FALSE(moves(instant(above), half)) << "the power one ulp under the gate";
        EXPECT_FALSE(moves(instant(at, sample(0.5)), half)) << "the mean alone under the gate";
        EXPECT_FALSE(moves(instant(at, sample{1}, sample(0.5)), half)) << "the envelope alone under the gate";
    }

    /// A mono stage's state after one frame of `x`, from a gain and a carry the test sets.
    template <typename T>
    struct one_step {
        T g;
        T e;
        T d;
    };

    template <typename T>
    one_step<T> step_from(const catenae::agc_numbers<T, 1>& numbers, T g0, T e0, T x) {
        running<catenae::agc<T, 1>> r(catenae::agc<T, 1>(catenae::agc_design<T, 1>::from_table(numbers)));
        r.st.gain    = g0;
        r.st.carry   = e0;
        r.st.applied = std::exp(g0);
        model<T, 1> md{numbers};
        md.g = g0;
        md.e = e0;
        md.a = r.st.applied;
        md.detect(&x);
        T y = T{0};
        r.run(&x, &y, 1);
        EXPECT_TRUE(state_is_model(r.st, md));
        T d = numbers.target - T(0.5) * std::log(x * x);
        d   = std::min(std::max(d, numbers.min_gain), numbers.max_gain);
        return {r.st.gain, r.st.carry, d};
    }

    // @relation(CAT-AGC-006, CAT-AGC-007, scope=function)
    TYPED_TEST(agc_formats, TheStepGoesTowardAndNeverPast) {
        using sample = TypeParam;
        // Means whose steps are 1, an attack's step of 1/4 and a release's of 1/8.
        const catenae::agc_numbers<sample, 1> n{sample{0}, sample(1e-10), sample{2},     sample{-2}, sample{1},
                                                sample{1}, sample(0.25),  sample(0.125), {sample{1}}};
        const sample                          quiet = sample(0.5); // asks for ln 2 = 0.69 nepers
        const sample                          loud  = sample(2.0); // asks for -0.69
        // Rising, a carry that would take the step past the gain asked for: the gain is that.
        one_step<sample> s = step_from(n, sample{0}, sample{-10}, quiet);
        EXPECT_EQ(s.g, s.d);
        EXPECT_EQ(s.e, sample{0});
        // Rising, a carry that would take it the wrong way: it stays.
        s = step_from(n, sample(0.1), sample{10}, quiet);
        EXPECT_EQ(s.g, sample(0.1));
        EXPECT_EQ(s.e, sample{0});
        // Falling, each sign of carry.
        s = step_from(n, sample(0.1), sample{10}, loud);
        EXPECT_EQ(s.g, s.d);
        EXPECT_EQ(s.e, sample{0});
        s = step_from(n, sample(0.1), sample{-10}, loud);
        EXPECT_EQ(s.g, sample(0.1));
        EXPECT_EQ(s.e, sample{0});
        // A carry smaller than the step is taken with it, and the next carry is what it left.
        s = step_from(n, sample(0.1), std::numeric_limits<sample>::epsilon(), quiet);
        EXPECT_GT(s.g, sample(0.1));
        EXPECT_LT(s.g, s.d);
        // A time of 0: the gain asked for, within an ulp, from below and from above.
        const catenae::agc_numbers<sample, 1> now{sample{0}, sample(1e-10), sample{2}, sample{-2}, sample{1},
                                                  sample{1}, sample{1},     sample{1}, {sample{1}}};
        for (const sample x : {quiet, loud}) {
            s = step_from(now, sample(0.3), sample{0}, x);
            EXPECT_LE(std::fabs(s.g - s.d), std::numeric_limits<sample>::epsilon() * std::fabs(s.d)) << x;
        }
        // A reversal: a fall, then a rise, each between where the gain was and where it was asked.
        const one_step<sample> down = step_from(n, sample(1.5), sample{0}, loud);
        EXPECT_LE(down.g, sample(1.5));
        EXPECT_GE(down.g, down.d);
        const one_step<sample> up = step_from(n, down.g, down.e, sample(0.1)); // asks for the most, 2 nepers
        EXPECT_GT(up.d, down.g);
        EXPECT_GE(up.g, down.g);
        EXPECT_LE(up.g, up.d);
        // Over many gains, carries and levels: between, or 0 where an end is within 2^-64 of 0.
        noise r(41);
        for (int i = 0; i < 4000; ++i) {
            const sample g0 = static_cast<sample>(2.0 * r.unit() - 1.0) * (i % 7 == 0 ? sample(1e-19) : sample{2});
            const sample e0 =
                static_cast<sample>(r.normal()) * (i % 3 == 0 ? sample{1} : std::numeric_limits<sample>::epsilon());
            const sample x     = static_cast<sample>(amp(-40.0 + 60.0 * r.unit()));
            s                  = step_from(n, g0, e0, x);
            const bool between = s.g >= std::min(g0, s.d) && s.g <= std::max(g0, s.d);
            const bool rested =
                same_bits(s.g, sample{0}) && (std::fabs(g0) < sample(k_rest) || std::fabs(s.d) < sample(k_rest));
            ASSERT_TRUE(between || rested) << g0 << " toward " << s.d << " with a carry of " << e0 << " gave " << s.g;
        }
    }

    // @relation(CAT-AGC-002, CAT-AGC-003, CAT-AGC-006, scope=function)
    TYPED_TEST(agc_formats, TheValuesComeToRestExactly) {
        using sample = TypeParam;
        // Both limits 0: the gain asked for is exactly 0, and a gain set away from it falls or
        // rises to exactly 0, its carry with it, never subnormal on the way.
        const agc_spec spec =
            short_times().with_max_gain_db(0.0).with_min_gain_db(0.0).with_attack_frames(64.0).with_release_frames(
                128.0);
        const auto stage = catenae::agc<sample, 1>::from_spec(spec);
        ASSERT_TRUE(stage.has_value());
        for (const double start : {1.0, -1.0}) {
            running<catenae::agc<sample, 1>> r(*stage);
            r.st.gain    = static_cast<sample>(start);
            r.st.applied = std::exp(r.st.gain);
            model<sample, 1> md{stage->design().numbers()};
            md.g                             = r.st.gain;
            md.a                             = r.st.applied;
            const std::vector<sample> x      = square<sample>(1, 12000, -20.0);
            std::size_t               frames = 0;
            for (std::size_t f = 0; f < x.size() && !same_bits(r.st.gain, sample{0}); ++f, ++frames) {
                sample y = sample{0};
                r.run(&x[f], &y, 1);
                md.detect(&x[f]);
                ASSERT_TRUE(state_is_model(r.st, md)) << f;
                ASSERT_FALSE(subnormal(r.st.gain) || subnormal(r.st.carry)) << f;
            }
            ASSERT_TRUE(same_bits(r.st.gain, sample{0})) << start;
            EXPECT_TRUE(same_bits(r.st.carry, sample{0}));
            const double tau = start > 0 ? 64.0 : 128.0;
            EXPECT_LE(static_cast<double>(frames), std::ceil(tau * 44.5)) << start;
            // Counts as unsigned: newlib-nano's printf, on the bare-metal legs, has no %zu.
            std::printf("[ measured ] agc %s: a gain of %+.0f neper rests at exactly 0 after %u frames, tau %.0f\n",
                        sizeof(sample) == 4 ? "float" : "double", start, static_cast<unsigned>(frames), tau);
        }
    }

    // @relation(CAT-AGC-008, CAT-AGC-011, scope=function)
    TYPED_TEST(agc_formats, UnderTheGateTheGainKeepsItsBitsAcrossCalls) {
        using sample     = TypeParam;
        using stage_t    = catenae::agc<sample, 2>;
        const auto stage = stage_t::from_spec(short_times());
        ASSERT_TRUE(stage.has_value());
        const sample gate = stage->design().numbers().gate;
        for (const std::size_t call : {std::size_t{1}, std::size_t{17}, std::size_t{4096}}) {
            running<stage_t>    r(*stage);
            std::vector<sample> passage = bursts<sample>(2, {-25.0}, 3000, 0, 5);
            r.run_all(passage, 333);
            ASSERT_FALSE(same_bits(r.st.gain, sample{0}));
            std::vector<sample> quiet = bursts<sample>(2, {-75.0}, 20000, 0, 6);
            bool                held  = false;
            sample              gain  = sample{0};
            sample              carry = sample{0};
            for (std::size_t at = 0; at < quiet.size() / 2; at += call) {
                const std::size_t n = std::min(call, quiet.size() / 2 - at);
                r.run(quiet.data() + at * 2, quiet.data() + at * 2, n);
                if (held) {
                    ASSERT_TRUE(same_bits(r.st.gain, gain) && same_bits(r.st.carry, carry)) << call << " at " << at;
                }
                else if (r.st.envelope < gate) {
                    held  = true;
                    gain  = r.st.gain;
                    carry = r.st.carry;
                }
            }
            EXPECT_TRUE(held);
        }
    }

    // @relation(CAT-AGC-010, scope=function)
    TYPED_TEST(agc_formats, AtUnityTheOutputIsTheInputBitForBit) {
        using sample = TypeParam;
        const auto stage =
            catenae::agc<sample, 2>::from_spec(short_times().with_max_gain_db(0.0).with_min_gain_db(0.0));
        const auto x = bursts<sample>(2, {-80.0, -40.0, -10.0, 0.0, 12.0}, 1000, 100, 7);
        ASSERT_TRUE(stage.has_value());
        for (const bool in_place : {false, true}) {
            EXPECT_TRUE(catenae_test::bit_equal(output_of(*stage, x, 3, in_place), x));
        }
    }

    // @relation(CAT-AGC-012, CAT-AGC-002, CAT-AGC-003, scope=function)
    TYPED_TEST(agc_formats, WhenASignalStops) {
        using sample     = TypeParam;
        using stage_t    = catenae::agc<sample, 1>;
        const auto stage = stage_t::from_spec(short_times());
        ASSERT_TRUE(stage.has_value());
        const auto& n = stage->design().numbers();
        for (const double level : {-10.0, -30.0, -45.0}) {
            running<stage_t>    r(*stage);
            std::vector<sample> passage = square<sample>(1, 4000, level);
            r.run_all(passage, 4000);
            const double q0     = static_cast<double>(r.st.envelope);
            const double m0     = static_cast<double>(r.st.mean);
            std::size_t  moving = 0, envelope_rest = 0, mean_rest = 0;
            sample       gain  = r.st.gain;
            bool         still = false;
            for (std::size_t f = 1; f <= 20000; ++f) {
                sample x = sample{0};
                sample y = sample(1);
                r.run(&x, &y, 1);
                ASSERT_TRUE(same_bits(y, sample{0})) << "silence out at once, frame " << f;
                ASSERT_FALSE(subnormal(r.st.envelope) || subnormal(r.st.mean)) << f;
                if (r.st.envelope >= n.gate && r.st.mean >= n.gate) {
                    ASSERT_FALSE(still) << "the gain moved again at frame " << f;
                    moving = f;
                    gain   = r.st.gain;
                }
                else {
                    still = true;
                    ASSERT_TRUE(same_bits(r.st.gain, gain)) << f;
                }
                if (envelope_rest == 0 && same_bits(r.st.envelope, sample{0})) {
                    envelope_rest = f;
                }
                if (mean_rest == 0 && same_bits(r.st.mean, sample{0})) {
                    mean_rest = f;
                }
            }
            EXPECT_LE(static_cast<double>(moving), std::ceil(16.0 * std::log(q0 / static_cast<double>(n.gate))))
                << level;
            ASSERT_GT(envelope_rest, 0u);
            ASSERT_GT(mean_rest, 0u);
            EXPECT_LE(static_cast<double>(envelope_rest), std::ceil(16.0 * (44.5 + std::log(q0)))) << level;
            EXPECT_LE(static_cast<double>(mean_rest), std::ceil(96.0 * (44.5 + std::log(m0)))) << level;
            std::printf("[ measured ] agc %s at %+.0f dB: the gain moved on %u frames of silence (bound %.0f); the "
                        "envelope rests after %u (bound %.0f), the mean after %u (bound %.0f)\n",
                        sizeof(sample) == 4 ? "float" : "double", level, static_cast<unsigned>(moving),
                        std::ceil(16.0 * std::log(q0 / static_cast<double>(n.gate))),
                        static_cast<unsigned>(envelope_rest), std::ceil(16.0 * (44.5 + std::log(q0))),
                        static_cast<unsigned>(mean_rest), std::ceil(96.0 * (44.5 + std::log(m0))));
        }
    }

    /// The settled gain at a square wave of `level` dB: its distance in dB from the gain the power
    /// asks for, and whether it is exactly the gain its own mean asks for and stays so.
    template <typename T>
    double settled_off(const agc_spec& spec, double level, std::size_t frames) {
        using stage_t    = catenae::agc<T, 1>;
        const auto stage = stage_t::from_spec(spec);
        EXPECT_TRUE(stage.has_value());
        const auto&      n = stage->design().numbers();
        running<stage_t> r(*stage);
        const T          a = static_cast<T>(amp(level));
        std::vector<T>   x(4096);
        for (std::size_t at = 0; at < frames; at += x.size()) {
            for (std::size_t i = 0; i < x.size(); ++i) {
                x[i] = (i & 1u) != 0 ? a : -a;
            }
            r.run(x.data(), x.data(), std::min(x.size(), frames - at) & ~std::size_t{1});
        }
        const T asked = std::min(std::max(n.target - T(0.5) * std::log(r.st.mean), n.min_gain), n.max_gain);
        EXPECT_TRUE(same_bits(r.st.gain, asked)) << level << ": the gain is the gain its mean asks for";
        const T gain = r.st.gain;
        const T mean = r.st.mean;
        for (std::size_t i = 0; i < 1000; ++i) {
            T v = (i & 1u) != 0 ? a : -a;
            r.run(&v, &v, 1);
        }
        EXPECT_TRUE(same_bits(r.st.gain, gain) && same_bits(r.st.mean, mean)) << level << ": still";
        const double power = static_cast<double>(a) * static_cast<double>(a);
        const double exact =
            std::min(std::max(static_cast<double>(n.target) - 0.5 * std::log(power), static_cast<double>(n.min_gain)),
                     static_cast<double>(n.max_gain));
        return std::fabs(static_cast<double>(gain) - exact) * k_db;
    }

    // @relation(CAT-AGC-014, CAT-AGC-040, scope=function)
    TYPED_TEST(agc_formats, TheStaticLine) {
        using sample        = TypeParam;
        const agc_spec spec = short_times()
                                  .with_integration_frames(16.0)
                                  .with_gate_frames(4.0)
                                  .with_attack_frames(32.0)
                                  .with_release_frames(64.0);
        double worst = 0.0;
        for (const double level : {-49.0, -46.0, -44.0, -40.0, -30.0, -20.0, -10.0, -8.0, -4.0, 0.0}) {
            worst = std::max(worst, settled_off<sample>(spec, level, 60 * 64));
        }
        const double bound = std::is_same<sample, double>::value ? 1e-9 : 3e-7 * 16.0 + 1e-5;
        EXPECT_LE(worst, bound);
        std::printf("[ measured ] agc %s, the static line at an integration of 16 frames: %.3g dB at worst\n",
                    sizeof(sample) == 4 ? "float" : "double", worst);
#ifndef CATENAE_TEST_EMULATED // 60 times 131,072 frames at each level: the hosted legs' test
        for (const double integration : {9600.0, 131072.0}) {
            const agc_spec slow = spec.with_integration_frames(integration).with_release_frames(integration);
            double         far  = 0.0;
            for (const double level : {-40.0, -20.0, -10.0}) {
                far = std::max(far, settled_off<sample>(slow, level, static_cast<std::size_t>(60.0 * integration)));
            }
            EXPECT_LE(far, (std::is_same<sample, double>::value ? 1e-9 : 3e-7 * integration + 1e-5)) << integration;
            if (std::is_same<sample, float>::value) {
                // The requirement's figures in float, to their last digit.
                EXPECT_NEAR(far, integration < 10000.0 ? 0.0019 : 0.027, integration < 10000.0 ? 0.00005 : 0.0005)
                    << integration;
            }
            std::printf("[ measured ] agc %s, the static line at an integration of %.0f frames: %.3g dB at worst\n",
                        sizeof(sample) == 4 ? "float" : "double", integration, far);
        }
#endif
    }

    /// From rest, the worst fraction of the distance by which the gain misses 1 - exp(-N / tau)
    /// after N frames: a level that asks for +6 dB rises by the release, one that asks for -6 dB
    /// falls by the attack.
    template <typename T>
    double times_missed(const catenae::agc<T, 1>& stage, double attack, double release) {
        double worst = 0.0;
        for (const double level : {-26.0, -14.0}) {
            running<catenae::agc<T, 1>> r(stage);
            const T                     a    = static_cast<T>(amp(level));
            const T                     d    = stage.design().numbers().target - T(0.5) * std::log(a * a);
            const double                tau  = level < -20.0 ? release : attack;
            std::size_t                 done = 0;
            for (const double times : {0.25, 0.5, 1.0, 2.0, 3.0}) {
                const auto upto = static_cast<std::size_t>(times * tau);
                for (; done < upto; ++done) {
                    T v = (done & 1u) != 0 ? a : -a;
                    r.run(&v, &v, 1);
                }
                const double covered = static_cast<double>(r.st.gain) / static_cast<double>(d);
                const double exact   = -std::expm1(-static_cast<double>(upto) / tau);
                worst                = std::max(worst, std::fabs(covered - exact) / exact);
            }
        }
        return worst;
    }


    // @relation(CAT-AGC-015, scope=function)
    TYPED_TEST(agc_formats, TheTimesOfTheGain) {
        using sample = TypeParam;
        double worst = 0.0;
        for (const double attack : {192.0, 191.5}) {
            for (const double release : {1920.0, 1919.25}) {
                const agc_spec spec = short_times()
                                          .with_integration_frames(0.0)
                                          .with_gate_frames(0.0)
                                          .with_attack_frames(attack)
                                          .with_release_frames(release);
                const auto stage = catenae::agc<sample, 1>::from_spec(spec);
                ASSERT_TRUE(stage.has_value());
                worst = std::max(worst, times_missed(*stage, attack, release));
            }
        }
        EXPECT_LE(worst, 1e-6);
        std::printf("[ measured ] agc %s, the gain's times: %.3g of the distance at worst\n",
                    sizeof(sample) == 4 ? "float" : "double", worst);
        // Times of 0: the gain asked for, within an ulp, after one frame.
        const auto now = catenae::agc<sample, 1>::from_spec(short_times()
                                                                .with_integration_frames(0.0)
                                                                .with_gate_frames(0.0)
                                                                .with_attack_frames(0.0)
                                                                .with_release_frames(0.0));
        ASSERT_TRUE(now.has_value());
        for (const double level : {-26.0, -14.0}) {
            running<catenae::agc<sample, 1>> r(*now);
            sample                           v = static_cast<sample>(amp(level));
            const sample                     d = now->design().numbers().target - sample(0.5) * std::log(v * v);
            r.run(&v, &v, 1);
            EXPECT_LE(std::fabs(r.st.gain - d), std::numeric_limits<sample>::epsilon() * std::fabs(d)) << level;
        }
    }

    // @relation(CAT-AGC-016, scope=function)
    TYPED_TEST(agc_formats, TheTimesOfTheMeans) {
        using sample = TypeParam;
        double worst = 0.0;
        for (const double integration : {96.0, 95.5}) {
            for (const double gate_frames : {16.0, 15.75}) {
                const auto stage = catenae::agc<sample, 1>::from_spec(
                    short_times().with_integration_frames(integration).with_gate_frames(gate_frames));
                ASSERT_TRUE(stage.has_value());
                running<catenae::agc<sample, 1>> r(*stage);
                const sample                     a     = static_cast<sample>(amp(-12.0));
                const double                     power = static_cast<double>(a) * static_cast<double>(a);
                std::size_t                      done  = 0;
                for (const std::size_t upto : {std::size_t{1}, std::size_t{8}, std::size_t{16}, std::size_t{50},
                                               std::size_t{96}, std::size_t{300}}) {
                    for (; done < upto; ++done) {
                        sample v = (done & 1u) != 0 ? a : -a;
                        r.run(&v, &v, 1);
                    }
                    const double n    = static_cast<double>(upto);
                    const double mean = power * -std::expm1(-n / integration);
                    const double env  = power * -std::expm1(-n / gate_frames);
                    worst             = std::max({worst, std::fabs(static_cast<double>(r.st.mean) - mean) / power,
                                                  std::fabs(static_cast<double>(r.st.envelope) - env) / power});
                }
            }
        }
        EXPECT_LE(worst, (std::is_same<sample, double>::value ? 1e-12 : 1e-5));
        std::printf("[ measured ] agc %s, the means' times: %.3g of the power at worst\n",
                    sizeof(sample) == 4 ? "float" : "double", worst);
    }

    /// The largest rise of a mono stage's gain over any `window` frames, from its least gain toward
    /// its most: a square wave at `from` dB, then at `to` dB.
    template <typename T>
    double largest_rise(const agc_spec& spec, double from, double to, std::size_t settle, std::size_t frames,
                        std::size_t window) {
        const auto                  stage = catenae::agc<T, 1>::from_spec(spec);
        running<catenae::agc<T, 1>> r(*stage);
        std::vector<T>              x = square<T>(1, settle, from);
        r.run_all(x, 4096);
        const T             a = static_cast<T>(amp(to));
        std::vector<double> g(frames);
        for (std::size_t i = 0; i < frames; ++i) {
            T v = (i & 1u) != 0 ? a : -a;
            r.run(&v, &v, 1);
            g[i] = r.gain_db();
        }
        double most = 0.0;
        for (std::size_t i = 0; i + window < frames; ++i) {
            most = std::max(most, g[i + window] - g[i]);
        }
        return most;
    }

    // @relation(CAT-AGC-017, scope=function)
    TYPED_TEST(agc_formats, TheRateOfRise) {
        using sample        = TypeParam;
        const agc_spec spec = short_times().with_integration_frames(0.0).with_gate_frames(0.0);
        const double   rise = largest_rise<sample>(spec, -6.0, -46.0, 4000, 6000, 480);
        EXPECT_LE(rise, 36.0 * -std::expm1(-480.0 / 1920.0) + 1e-5);
        EXPECT_GT(rise, 36.0 * -std::expm1(-480.0 / 1920.0) - 0.01);
#ifndef CATENAE_TEST_EMULATED // a minute at 48 kHz: the hosted legs' test
        const double second = largest_rise<sample>(microphone(), -8.0, -44.0, 30 * 48000, 30 * 48000, 48000);
        EXPECT_LE(second, 36.0 * -std::expm1(-48000.0 / 150000.0) + 1e-5);
        // The requirement's figures, to their last digit: the bound, and the fastest second's rise.
        EXPECT_NEAR(36.0 * -std::expm1(-48000.0 / 150000.0), 9.86, 0.005);
        EXPECT_NEAR(second, 7.80, 0.005);
        std::printf("[ measured ] agc %s at the microphone's times: %.2f dB in a second at most (bound %.2f)\n",
                    sizeof(sample) == 4 ? "float" : "double", second, 36.0 * -std::expm1(-48000.0 / 150000.0));
#endif
    }

    // @relation(CAT-AGC-018, scope=function)
    TYPED_TEST(agc_formats, TheWeightingIsTheDetectorsAlone) {
        using sample = TypeParam;
        // A tone at 50 Hz under a high-pass at 1 kHz: under the gate with the weighting, over it
        // without. With it the gain holds at unity and the output is the input.
        using hp = catenae::biquad<sample, 1>;
        const auto hpass =
            catenae::biquad_design<sample>::from_spec(catenae::biquad_spec{}
                                                          .with_response(catenae::biquad_response::highpass)
                                                          .with_frequency(1000.0 / 48000.0)
                                                          .with_q(0.7071));
        ASSERT_TRUE(hpass.has_value());
        const auto weighted = catenae::agc<sample, 1, hp>::from_spec(short_times(), hp{*hpass});
        const auto plain    = catenae::agc<sample, 1>::from_spec(short_times());
        ASSERT_TRUE(weighted.has_value() && plain.has_value());
        std::vector<sample> tone(9600);
        for (std::size_t i = 0; i < tone.size(); ++i) {
            tone[i] = static_cast<sample>(amp(-40.0) * std::sin(2.0 * k_pi * 50.0 * static_cast<double>(i) / 48000.0));
        }
        EXPECT_TRUE(catenae_test::bit_equal(output_of(*weighted, tone, 2, false), tone));
        running<catenae::agc<sample, 1>> bare(*plain);
        std::vector<sample>              moved = tone;
        bare.run_all(moved, 480);
        EXPECT_GT(bare.gain_db(), 10.0);
        // K-weighting: the gain is the model's fed by a separate biquad stage's output, and the
        // output is the input times it. And a weighting that does not run in place.
        const std::vector<sample> x             = bursts<sample>(2, {-30.0, -60.0, -15.0, -45.0, -5.0}, 900, 200, 8);
        const auto                check_against = [&x](const auto& stage, const auto& alone) {
            using alone_t = std::remove_cv_t<std::remove_reference_t<decltype(alone)>>;
            std::vector<sample> w(x.size());
            running<alone_t>    filter(alone);
            filter.run(x.data(), w.data(), x.size() / 2);
            model<sample, 2>          md{stage.design().numbers()};
            const std::vector<sample> y = output_of(stage, x, 4, true);
            for (std::size_t f = 0; f < x.size() / 2; ++f) {
                md.detect(w.data() + f * 2);
                for (std::size_t c = 0; c < 2; ++c) {
                    ASSERT_TRUE(same_bits(y[f * 2 + c], x[f * 2 + c] * md.a)) << f;
                }
            }
            EXPECT_GT(md.moved, std::size_t{100});
        };
        check_against(*catenae::agc<sample, 2, catenae::biquad<sample, 2, 2>, 7>::from_spec(
                          short_times(), k_weighting_stereo<sample>()),
                      k_weighting_stereo<sample>());
        using sides = catenae::mix<sample, 2, 2>;
        const sides ms{{sample(0.5), sample(0.5), sample(0.5), sample(-0.5)}, 0};
        check_against(*catenae::agc<sample, 2, sides, 5>::from_spec(short_times(), ms), ms);
    }

    // @relation(CAT-AGC-019, CAT-AGC-020, scope=function)
    TYPED_TEST(agc_formats, ADesignSetBetweenCalls) {
        using sample      = TypeParam;
        using stage_t     = catenae::agc<sample, 2>;
        auto       stage  = *stage_t::from_spec(short_times());
        const auto narrow = catenae::agc_design<sample, 2>::from_spec(
            short_times().with_max_gain_db(3.0).with_min_gain_db(-3.0).with_attack_frames(96.0), {1.0, 0.25});
        ASSERT_TRUE(narrow.has_value());
        running<stage_t> r(stage);
        // A passage that leaves the gain near +11 dB, then quiet until the envelope is under the gate.
        std::vector<sample> x = square<sample>(2, 30000, -34.0);
        r.run_all(x, 4096);
        ASSERT_GT(r.gain_db(), 10.0);
        std::vector<sample> hush = bursts<sample>(2, {-80.0}, 1000, 0, 16);
        r.run_all(hush, 100);
        ASSERT_LT(r.st.envelope, stage.design().numbers().gate);
        // The new design from the next call, over the state as it stands: the model, given the
        // state and the new numbers, agrees. Under the gate the gain keeps its bits, outside the
        // new limits; above it the gain falls inside them by the new attack.
        r.stage.set_design(*narrow);
        model<sample, 2> md{narrow->numbers()};
        md.q                      = r.st.envelope;
        md.m                      = r.st.mean;
        md.g                      = r.st.gain;
        md.e                      = r.st.carry;
        md.a                      = r.st.applied;
        const sample        held  = r.st.gain;
        std::vector<sample> quiet = bursts<sample>(2, {-80.0}, 2000, 0, 9);
        std::vector<sample> y     = quiet;
        r.run_all(y, 300);
        for (std::size_t f = 0; f < quiet.size() / 2; ++f) {
            md.detect(quiet.data() + f * 2);
        }
        EXPECT_TRUE(same_bits(r.st.gain, held));
        EXPECT_TRUE(state_is_model(r.st, md));
        std::vector<sample> loud = square<sample>(2, 2000, -34.0);
        std::vector<sample> z    = loud;
        r.run_all(z, 300);
        for (std::size_t f = 0; f < loud.size() / 2; ++f) {
            md.detect(loud.data() + f * 2);
        }
        EXPECT_TRUE(state_is_model(r.st, md));
        EXPECT_LE(r.gain_db(), 3.0 + 1e-4);
        EXPECT_GT(r.gain_db(), 2.9);
    }

    // @relation(CAT-AGC-021, scope=function)
    TEST(agc, FloatBesideDouble) {
        const auto         xd = bursts<double>(2, {-70.0, -30.0, -10.0, -40.0, 0.0, -75.0, -20.0}, 3000, 1000, 10);
        std::vector<float> xf(xd.size());
        std::transform(xd.begin(), xd.end(), xf.begin(), [](double v) { return static_cast<float>(v); });
        std::vector<double>              xdd(xf.begin(), xf.end()); // the same input, exactly, in double
        running<catenae::agc<float, 2>>  f(*catenae::agc<float, 2>::from_spec(short_times(), {1.0, 0.5}));
        running<catenae::agc<double, 2>> d(*catenae::agc<double, 2>::from_spec(short_times(), {1.0, 0.5}));
        double                           worst = 0.0;
        for (std::size_t at = 0; at < xf.size() / 2; ++at) {
            f.run(xf.data() + at * 2, xf.data() + at * 2, 1);
            d.run(xdd.data() + at * 2, xdd.data() + at * 2, 1);
            worst = std::max(worst, std::fabs(f.gain_db() - d.gain_db()));
        }
        EXPECT_LE(worst, 1e-5);
        std::printf("[ measured ] agc float beside double over bursts: %.3g dB at worst\n", worst);
    }

    // @relation(CAT-AGC-001, scope=function)
    TYPED_TEST(agc_formats, FiveChannelsWeighedAsBs1770Weighs) {
        using sample = TypeParam;
        using kw     = catenae::biquad<sample, 5, 2>;
        const kw       k{*catenae::k_weighting_design<sample>::from_spec(catenae::loudness_spec{48000.0})};
        const agc_spec spec  = short_times().with_release_frames(480.0);
        const auto     bs    = catenae::agc<sample, 5, kw>::from_spec(spec, {1.0, 1.0, 1.0, 1.41, 1.41}, k);
        const auto     equal = catenae::agc<sample, 5, kw>::from_spec(spec, k);
        ASSERT_TRUE(bs.has_value() && equal.has_value());
        // A 997 Hz tone in the surrounds alone, for 20 times the release: two copies of it, which the
        // M55's heap holds in double.
        std::vector<sample> ya(5 * 9600, sample{0});
        for (std::size_t f = 0; f < 9600; ++f) {
            const sample v =
                static_cast<sample>(amp(-30.0) * std::sin(2.0 * k_pi * 997.0 * static_cast<double>(f) / 48000.0));
            ya[f * 5 + 3] = v;
            ya[f * 5 + 4] = v;
        }
        running<catenae::agc<sample, 5, kw>> a(*bs);
        running<catenae::agc<sample, 5, kw>> b(*equal);
        std::vector<sample>                  yb = ya;
        a.run_all(ya, 512);
        b.run_all(yb, 512);
        EXPECT_NEAR(b.gain_db() - a.gain_db(), 10.0 * std::log10(1.41), 0.01);
    }

    // The stage from_spec() makes is the stage of the designer's design, bit for bit in what it writes,
    // and a spec the designer refuses is refused with its status; with a weighting as without.
    // @relation(CAT-STAGE-017, scope=function)
    TEST(agc, AStageIsMadeAsItsDesignIs) {
        const agc_spec good = short_times();
        const agc_spec bad  = good.with_min_gain_db(1.0);
        const auto     x    = bursts<float>(2, {-30.0, -60.0, -10.0}, 600, 100, 17);
        using plain         = catenae::agc<float, 2>;
        const auto made     = plain::from_spec(good, {1.0, 0.5});
        const auto design   = plain::design_type::from_spec(good, {1.0, 0.5});
        ASSERT_TRUE(made.has_value() && design.has_value());
        EXPECT_TRUE(catenae_test::bit_equal(output_of(*made, x, 3, false), output_of(plain{*design}, x, 3, false)));
        EXPECT_EQ(plain::from_spec(bad).error(), plain::design_type::from_spec(bad).error());
        using weighted  = catenae::agc<float, 2, catenae::biquad<float, 2, 2>>;
        const auto with = weighted::from_spec(good, k_weighting_stereo<float>());
        ASSERT_TRUE(with.has_value());
        EXPECT_TRUE(catenae_test::bit_equal(
            output_of(*with, x, 3, false),
            output_of(weighted{*weighted::design_type::from_spec(good), k_weighting_stereo<float>()}, x, 3, false)));
        EXPECT_EQ(weighted::from_spec(bad, k_weighting_stereo<float>()).error(),
                  plain::design_type::from_spec(bad).error());
    }

    // @relation(CAT-AGC-023, scope=function)
    TEST(agc, ItsBuffersAndItsWeightingAreCheckedAtTheAuditLevel) {
        using stage_t    = catenae::agc<float, 2>;
        const auto stage = stage_t::from_spec(short_times());
        ASSERT_TRUE(stage.has_value());
        typename stage_t::state     st;
        typename stage_t::workspace ws{};
        stage->reset(st);
        std::array<float, 64> buffer{};
        EXPECT_EQ(
            stage->run(st, ws, catenae::span<const float>(buffer.data(), 32), catenae::span<float>(buffer.data(), 32)),
            16u);
        EXPECT_EQ(stage->run(st, ws, catenae::span<const float>(buffer.data(), 32),
                             catenae::span<float>(buffer.data() + 32, 32)),
                  16u);
        using broken_t = catenae::agc<float, 2, short_writer<2>>;
        const broken_t               broken(stage->design(), short_writer<2>{});
        typename broken_t::state     bst;
        typename broken_t::workspace bws{};
        broken.reset(bst);
        if constexpr (CATENAE_CHECKS == CATENAE_CHECKS_AUDIT) {
            CATENAE_EXPECT_CHECK(catenae::check::index_out_of_range,
                                 static_cast<void>(stage->run(st, ws, catenae::span<const float>(buffer.data(), 32),
                                                              catenae::span<float>(buffer.data() + 32, 16))));
            CATENAE_EXPECT_CHECK(catenae::check::buffers_overlap,
                                 static_cast<void>(stage->run(st, ws, catenae::span<const float>(buffer.data(), 32),
                                                              catenae::span<float>(buffer.data() + 2, 32))));
            CATENAE_EXPECT_CHECK(catenae::check::invariant,
                                 static_cast<void>(broken.run(bst, bws, catenae::span<const float>(buffer.data(), 32),
                                                              catenae::span<float>(buffer.data(), 32))));
        }
    }

    // @relation(CAT-AGC-024, scope=function)
    TEST(agc, WhatItHolds) {
        using plain = catenae::agc<float, 2>;
        EXPECT_EQ(sizeof(plain), 40u);
        EXPECT_EQ(sizeof(plain::state), 20u);
        EXPECT_TRUE((std::is_same<plain::workspace, catenae::no_workspace>::value));
        using bq       = catenae::biquad<float, 2, 2>;
        using weighted = catenae::agc<float, 2, bq>;
        EXPECT_EQ(sizeof(weighted), sizeof(catenae::agc_design<float, 2>) + sizeof(bq));
        EXPECT_EQ(sizeof(weighted::state), 20u + sizeof(catenae::stage_traits<bq>::state));
        EXPECT_GE(sizeof(weighted::workspace), 64u * 2u * sizeof(float) + sizeof(catenae::stage_traits<bq>::workspace));
        EXPECT_LE(sizeof(weighted::workspace), 64u * 2u * sizeof(float) + sizeof(catenae::stage_traits<bq>::workspace)
                                                   + alignof(weighted::workspace));
        // Through named counts: where std::size_t is unsigned, a cast of a sizeof itself is one to
        // its own type, which the warning set refuses.
        const std::size_t configuration = sizeof(weighted);
        const std::size_t state         = sizeof(weighted::state);
        const std::size_t workspace     = sizeof(weighted::workspace);
        std::printf("[ measured ] agc<float, 2, biquad<float, 2, 2>>: %u bytes of configuration, %u of state, %u "
                    "of workspace\n",
                    static_cast<unsigned>(configuration), static_cast<unsigned>(state),
                    static_cast<unsigned>(workspace));
    }

    // @relation(CAT-AGC-032, scope=function)
    TEST(agc, WhatTheStagePassesOn) {
        using bq = catenae::biquad<float, 2, 2>;
        EXPECT_FALSE((catenae::holds_view<catenae::agc<float, 2>>::value));
        EXPECT_FALSE((catenae::is_chain<catenae::agc<float, 2>>::value));
        EXPECT_FALSE((catenae::holds_view<catenae::agc<float, 2, bq>>::value));
        EXPECT_FALSE((catenae::is_chain<catenae::agc<float, 2, bq>>::value));
        using viewing = viewing_gain<2>;
        EXPECT_TRUE((catenae::holds_view<catenae::agc<float, 2, viewing>>::value));
        EXPECT_FALSE((catenae::is_chain<catenae::agc<float, 2, viewing>>::value));
        const auto strip      = catenae::chain(k_weighting_stereo<float>()) | catenae::gain<float, 2>{1.0f, 0};
        using channel_strip_t = std::remove_const_t<decltype(strip)>;
        EXPECT_TRUE((catenae::is_chain<catenae::agc<float, 2, channel_strip_t>>::value));
        EXPECT_FALSE((catenae::holds_view<catenae::agc<float, 2, channel_strip_t>>::value));
        // A chain as the weighting runs as any weighting does.
        const auto around = catenae::agc<float, 2, channel_strip_t>::from_spec(short_times(), strip);
        ASSERT_TRUE(around.has_value());
        const auto x = bursts<float>(2, {-30.0, -60.0, -10.0}, 600, 100, 11);
        EXPECT_TRUE(catenae_test::bit_equal(
            output_of(*around, x, 3, true),
            output_of(*catenae::agc<float, 2, bq>::from_spec(short_times(), k_weighting_stereo<float>()), x, 5,
                      false)));
    }

    // @relation(CAT-AGC-038, scope=function)
    TYPED_TEST(agc_limits, TheChannelsPowersAdd) {
        using sample        = TypeParam;
        const agc_spec spec = short_times()
                                  .with_integration_frames(96.0)
                                  .with_gate_frames(16.0)
                                  .with_attack_frames(64.0)
                                  .with_release_frames(128.0);
        running<catenae::agc<sample, 1>> mono(*catenae::agc<sample, 1>::from_spec(spec));
        running<catenae::agc<sample, 2>> stereo(*catenae::agc<sample, 2>::from_spec(spec));
        std::vector<word_of<sample>>     one = square<sample>(1, 60 * 128, -30.0);
        std::vector<word_of<sample>>     two = square<sample>(2, 60 * 128, -30.0);
        mono.run_all(one, 1000);
        stereo.run_all(two, 1000);
        EXPECT_NEAR(mono.gain_db() - stereo.gain_db(), 10.0 * std::log10(2.0), 0.01);
    }

    // @relation(CAT-AGC-008, CAT-AGC-039, scope=function)
    TYPED_TEST(agc_formats, AFrameThatIsNotFiniteMovesNothing) {
        using sample  = TypeParam;
        using stage_t = catenae::agc<sample, 2>;
        running<stage_t>    r(*stage_t::from_spec(short_times()));
        std::vector<sample> x = bursts<sample>(2, {-30.0}, 2000, 0, 12);
        r.run_all(x, 500);
        std::vector<std::array<sample, 2>> frames = {{std::numeric_limits<sample>::quiet_NaN(), sample(0.1)},
                                                     {sample(0.1), std::numeric_limits<sample>::infinity()},
                                                     {-std::numeric_limits<sample>::infinity(), sample(0.1)}};
        if constexpr (std::is_same<sample, float>::value) {
            frames.push_back({sample(1e20), sample(0.1)}); // its square is infinite in float
        }
        else {
            frames.push_back({sample(1e200), sample(0.1)});
        }
        for (const auto& frame : frames) {
            const typename stage_t::state before = r.st;
            std::array<sample, 2>         out{};
            r.run(frame.data(), out.data(), 1);
            EXPECT_EQ(std::memcmp(&before, &r.st, sizeof before), 0) << frame[0] << ", " << frame[1];
            for (std::size_t c = 0; c < 2; ++c) {
                const sample expected = frame[c] * before.applied;
                EXPECT_TRUE(same_bits(out[c], expected) || (std::isnan(out[c]) && std::isnan(expected)));
            }
        }
        // A weighting the NaN poisons: the gain keeps its bits on every later frame, until reset.
        using bq = catenae::biquad<sample, 2, 2>;
        running<catenae::agc<sample, 2, bq>> w(
            *catenae::agc<sample, 2, bq>::from_spec(short_times(), k_weighting_stereo<sample>()));
        std::vector<sample> y = bursts<sample>(2, {-30.0}, 2000, 0, 13);
        w.run_all(y, 500);
        std::array<sample, 2> nan{std::numeric_limits<sample>::quiet_NaN(), sample{0}};
        w.run(nan.data(), nan.data(), 1);
        const sample        gain  = w.st.gain;
        std::vector<sample> after = bursts<sample>(2, {-60.0, -10.0, -30.0}, 2000, 0, 14);
        w.run_all(after, 333);
        EXPECT_TRUE(same_bits(w.st.gain, gain));
        w.stage.reset(w.st);
        std::vector<sample> again = bursts<sample>(2, {-10.0}, 2000, 0, 15);
        w.run_all(again, 333);
        EXPECT_FALSE(same_bits(w.st.gain, sample{0}));
    }

    // ---- The microphone's numbers, and the limits: the hosted legs' ----

#ifndef CATENAE_TEST_EMULATED

    /// A word of T in full scales.
    template <typename T>
    double value_of(word_of<T> x) {
        if constexpr (std::is_floating_point<T>::value) {
            return static_cast<double>(x);
        }
        else {
            return std::ldexp(static_cast<double>(x), -catenae::format_traits<T>::fraction_bits);
        }
    }

    template <typename T>
    const char* name_of() {
        return std::is_same<T, float>::value ? "float" : (std::is_same<T, double>::value ? "double" : "q31");
    }

    /// Speech-like bursts at 48 kHz, mono: syllables of noise under a raised cosine, 4 a second, in
    /// words of 2 to 5 with gaps of 100 to 400 ms, in sentences of 3 to 7 words with pauses of 0.5
    /// to 3 s, each syllable's level drawn about `level_db` with a deviation of `spread_db`, their
    /// mean power kept at `level_db`; and white noise at `room_db` under all of it. `kind` marks a
    /// frame 0 in a syllable, 1 in a word's gap and 2 in a pause.
    struct speech {
        std::vector<double> x;
        std::vector<int>    kind;
    };

    speech speech_at(double seconds, double level_db, double spread_db, double room_db, std::uint32_t seed) {
        noise      r(seed);
        speech     s;
        const auto frames = static_cast<std::size_t>(seconds * 48000.0);
        s.x.assign(frames, 0.0);
        s.kind.assign(frames, 2);
        std::size_t  at = 24000;
        const double ln = spread_db * std::log(10.0) / 10.0;
        const double a  = amp(level_db) * std::sqrt(8.0 / 3.0) * std::exp(-ln * ln / 4.0);
        while (at < frames) {
            const int words = 3 + static_cast<int>(r.unit() * 5.0);
            for (int w = 0; w < words && at < frames; ++w) {
                const int syllables = 2 + static_cast<int>(r.unit() * 4.0);
                for (int k = 0; k < syllables && at < frames; ++k) {
                    const auto   n   = static_cast<std::size_t>((0.18 + 0.14 * r.unit()) * 48000.0);
                    const double off = amp(spread_db * r.normal());
                    for (std::size_t i = 0; i < n && at < frames; ++i, ++at) {
                        const double env =
                            0.5 - 0.5 * std::cos(2.0 * k_pi * static_cast<double>(i) / static_cast<double>(n));
                        s.x[at]    = a * off * env * r.white();
                        s.kind[at] = 0;
                    }
                }
                const auto gap = static_cast<std::size_t>((0.1 + 0.3 * r.unit()) * 48000.0);
                for (std::size_t i = 0; i < gap && at < frames; ++i, ++at) {
                    s.kind[at] = 1;
                }
            }
            at += static_cast<std::size_t>((0.5 + 2.5 * r.unit()) * 48000.0);
        }
        noise room(seed + 1000);
        for (double& v : s.x) {
            v += amp(room_db) * room.white();
        }
        return s;
    }

    template <typename T>
    std::vector<word_of<T>> as(const std::vector<double>& x) {
        std::vector<word_of<T>> y(x.size());
        std::transform(x.begin(), x.end(), y.begin(), [](double v) { return to<T>(v); });
        return y;
    }

    /// The level of the frames of `kind` from `from` on, dB, of words of T.
    template <typename T>
    double level_of(const std::vector<word_of<T>>& y, const std::vector<int>& kind, int which, std::size_t from) {
        double      sum = 0.0;
        std::size_t n   = 0;
        for (std::size_t i = from; i < y.size(); ++i) {
            if (kind[i] == which) {
                sum += value_of<T>(y[i]) * value_of<T>(y[i]);
                ++n;
            }
        }
        return 10.0 * std::log10(sum / static_cast<double>(n));
    }

    template <typename T>
    double level_of(const std::vector<word_of<T>>& y, std::size_t from) {
        double sum = 0.0;
        for (std::size_t i = from; i < y.size(); ++i) {
            sum += value_of<T>(y[i]) * value_of<T>(y[i]);
        }
        return 10.0 * std::log10(sum / static_cast<double>(y.size() - from));
    }

    // @relation(CAT-AGC-033, scope=function)
    TYPED_TEST(agc_limits, NoiseAboveTheGateIsBroughtToTheTarget) {
        using sample = TypeParam;
        running<catenae::agc<sample, 1>> r(*catenae::agc<sample, 1>::from_spec(microphone()));
        noise                            s(21);
        std::vector<word_of<sample>>     x(60 * 48000);
        for (word_of<sample>& v : x) {
            v = to<sample>(amp(-40.0) * s.white());
        }
        r.run_all(x, 4800);
        const double out = level_of<sample>(x, 30 * 48000);
        EXPECT_NEAR(out, -20.02, 0.005); // the requirement's figure, to its last digit
        std::printf("[ measured ] agc %s: steady noise 10 dB above the gate leaves at %.3f dB, the target -20\n",
                    name_of<sample>(), out);
    }

    // @relation(CAT-AGC-034, scope=function)
    TYPED_TEST(agc_limits, NearTheGateTheLevelReadsLow) {
        using sample = TypeParam;
        // The target 20 dB under the microphone's, so every gain asked is within limits Q4.27 holds;
        // the levels are read settled, over the last 120 s of 240.
        const agc_spec wide = microphone().with_target_db(-40.0).with_min_gain_db(-36.0);
        double         out[3];
        int            k = 0;
        for (const double level : {-20.0, -40.0, -48.0}) {
            const speech                     s = speech_at(240.0, level, 5.0, -76.0, 7);
            running<catenae::agc<sample, 1>> r(*catenae::agc<sample, 1>::from_spec(wide));
            std::vector<word_of<sample>>     y = as<sample>(s.x);
            r.run_all(y, 4800);
            out[k++] = level_of<sample>(y, s.kind, 0, 120 * 48000);
        }
        const double ten = out[0] - out[1];
        const double two = out[0] - out[2];
        // The requirement's figures, to their last digit: 0.92 and 3.81 in float and double, 0.91
        // and 3.80 in q31.
        const bool floating = std::is_floating_point<sample>::value;
        EXPECT_NEAR(ten, floating ? 0.92 : 0.91, 0.005);
        EXPECT_NEAR(two, floating ? 3.81 : 3.80, 0.005);
        std::printf("[ measured ] agc %s: bursts 30 dB above the gate leave at %.2f dB; 10 dB above, %.2f dB under "
                    "that; 2 dB above, %.2f dB under\n",
                    name_of<sample>(), out[0], ten, two);
    }

    // @relation(CAT-AGC-035, scope=function)
    TYPED_TEST(agc_limits, AFluctuatingSignalSettlesUnderTheTarget) {
        using sample = TypeParam;
        double under[2];
        int    k = 0;
        for (const double fm : {1.0, 8.0}) {
            running<catenae::agc<sample, 1>> r(*catenae::agc<sample, 1>::from_spec(microphone()));
            noise                            s(11);
            std::vector<word_of<sample>>     x(120 * 48000);
            for (std::size_t i = 0; i < x.size(); ++i) {
                const double env =
                    std::sqrt(2.0 / 3.0) * (1.0 + std::sin(2.0 * k_pi * fm * static_cast<double>(i) / 48000.0));
                x[i] = to<sample>(amp(-30.0) * env * s.white());
            }
            r.run_all(x, 4800);
            under[k++] = -20.0 - level_of<sample>(x, 60 * 48000);
        }
        // The requirement's figures, to their last digit.
        EXPECT_NEAR(under[0], 1.7, 0.05);
        EXPECT_NEAR(under[1], 0.4, 0.05);
        std::printf("[ measured ] agc %s: noise modulated at 1 Hz settles %.2f dB under the target, at 8 Hz %.2f dB\n",
                    name_of<sample>(), under[0], under[1]);
        // Tones: the ripple of a sine's square biases the settled gain down, the more the lower.
        for (const auto& tone : {std::array<double, 2>{50.0, 0.023}, {100.0, 0.012}, {1000.0, 0.001}}) {
            const double                     hz = tone[0];
            running<catenae::agc<sample, 1>> r(*catenae::agc<sample, 1>::from_spec(microphone()));
            std::vector<word_of<sample>>     x(60 * 48000);
            for (std::size_t i = 0; i < x.size(); ++i) {
                x[i] = to<sample>(amp(-37.0) * std::sin(2.0 * k_pi * hz * static_cast<double>(i) / 48000.0));
            }
            r.run_all(x, 4800);
            const double off = -20.0 - level_of<sample>(x, 50 * 48000);
            EXPECT_GE(off, 0.0) << hz;
            EXPECT_LT(off, 0.03) << hz;
            EXPECT_NEAR(off, tone[1], 0.0005) << hz; // the requirement's figure, to its last digit
            std::printf("[ measured ] agc %s: a %.0f Hz tone settles %.3f dB under the target\n", name_of<sample>(), hz,
                        off);
        }
    }

    // @relation(CAT-AGC-036, scope=function)
    TYPED_TEST(agc_limits, AnOnsetIsOverTheTargetUntilTheGainFalls) {
        using sample = TypeParam;
        running<catenae::agc<sample, 1>> r(*catenae::agc<sample, 1>::from_spec(microphone()));
        noise                            s(13);
        std::vector<word_of<sample>>     x(60 * 48000);
        for (word_of<sample>& v : x) {
            v = to<sample>(amp(-46.0) * s.white());
        }
        r.run_all(x, 4800);
        const double held = r.gain_db();
        EXPECT_NEAR(held, 24.0, 1e-4);
        long   within = -1;
        double first  = 0.0;
        for (long i = 0; i < 10 * 48000 && within < 0; ++i) {
            word_of<sample> v = to<sample>(amp(-26.0) * s.white());
            r.run(&v, &v, 1);
            const double over = -26.0 + r.gain_db() + 20.0;
            if (i == 0) {
                first = over;
            }
            if (over < 3.0) {
                within = i;
            }
        }
        EXPECT_NEAR(first, 18.0, 0.01);
        EXPECT_EQ(within, 26781); // the requirement's count
        std::printf("[ measured ] agc %s: an onset of 20 dB is %.2f dB over the target, within 3 dB after %ld frames\n",
                    name_of<sample>(), first, within);
    }

    // @relation(CAT-AGC-037, scope=function)
    TYPED_TEST(agc_limits, TheTimesCountTheFramesOnWhichTheGainMoves) {
        using sample = TypeParam;
        long   frames[2];
        double share[2];
        for (int kind_of = 0; kind_of < 2; ++kind_of) {
            std::vector<double> x;
            if (kind_of == 0) {
                noise s(17);
                x.resize(std::size_t{120} * 48000, 0.0);
                for (double& v : x) {
                    v = amp(-36.0) * s.white();
                }
            }
            else {
                x = speech_at(120.0, -36.0, 5.0, -76.0, 17).x;
            }
            const auto                       stage = catenae::agc<sample, 1>::from_spec(microphone());
            const auto                       gate  = stage->design().numbers().gate;
            running<catenae::agc<sample, 1>> r(*stage);
            long                             t3    = -1;
            long                             moved = 0;
            for (std::size_t i = 0; i < x.size(); ++i) {
                word_of<sample> v = to<sample>(x[i]);
                r.run(&v, &v, 1);
                if (r.st.envelope >= gate && r.st.mean >= gate) {
                    ++moved;
                }
                if (t3 < 0 && -20.0 - (-36.0 + r.gain_db()) < 3.0) {
                    t3 = static_cast<long>(i);
                }
            }
            frames[kind_of] = t3;
            share[kind_of]  = static_cast<double>(moved) / static_cast<double>(x.size());
        }
        // The requirement's counts, and its share to its last digit.
        EXPECT_EQ(frames[0], 247244);
        EXPECT_EQ(frames[1], 428531);
        EXPECT_LT(share[1], 0.5);
        EXPECT_NEAR(share[1], 0.42, 0.005);
        std::printf("[ measured ] agc %s from reset: steady noise within 3 dB after %ld frames, bursts after %ld, the "
                    "gain having moved on %.2f of the bursts' frames\n",
                    name_of<sample>(), frames[0], frames[1], share[1]);
    }

    // @relation(CAT-AGC-004, CAT-AGC-005, CAT-AGC-022, scope=function)
    TYPED_TEST(agc_formats, ASteadyProgrammeAtItsTarget) {
        using sample        = TypeParam;
        using kw            = catenae::biquad<sample, 2, 2>;
        const agc_spec spec = agc_spec{}
                                  .with_target_db(-23.0)
                                  .with_reference_db(-0.691)
                                  .with_max_gain_db(12.0)
                                  .with_min_gain_db(-12.0)
                                  .with_gate_db(-50.0)
                                  .with_integration_frames(19200.0)
                                  .with_gate_frames(480.0)
                                  .with_attack_frames(48000.0)
                                  .with_release_frames(144000.0);
        using meter_t    = catenae::loudness_meter<sample, 2, 960, 5>;
        const auto meter = meter_t::from_spec(catenae::loudness_spec{48000.0});
        ASSERT_TRUE(meter.has_value());
        const auto loudness_after = [&meter](const agc_spec& s, double tone_db, double seconds) {
            running<catenae::agc<sample, 2, kw>> r(
                *catenae::agc<sample, 2, kw>::from_spec(s, k_weighting_stereo<sample>()));
            auto                st = std::make_unique<typename meter_t::state>(typename meter_t::state{});
            std::vector<sample> x(2 * 4800);
            const auto          frames = static_cast<std::size_t>(seconds * 48000.0);
            for (std::size_t at = 0; at < frames; at += 4800) {
                for (std::size_t i = 0; i < 4800; ++i) {
                    const sample v = static_cast<sample>(
                        amp(tone_db) * std::sin(2.0 * k_pi * 997.0 * static_cast<double>(at + i) / 48000.0));
                    x[i * 2]     = v;
                    x[i * 2 + 1] = v;
                }
                r.run(x.data(), x.data(), 4800);
                meter->analyze(*st, catenae::span<const sample>(x.data(), x.size()));
            }
            return std::pair<double, double>{static_cast<double>(meter_t::lufs(meter->result(*st).momentary)),
                                             r.gain_db()};
        };
        // A tone 10 dB under the target: after 30 s the output reads the target.
        const double at_target = loudness_after(spec, -33.0, 30.0).first;
        EXPECT_NEAR(at_target, -23.0, 0.05);
        // With the reference left at 0 the level is read 0.69 LU high, and the output settles low.
        const double unreferenced = loudness_after(spec.with_reference_db(0.0), -33.0, 30.0).first;
        EXPECT_NEAR(unreferenced, -23.691, 0.05);
        // A tone between the gate with the reference and the gate without: the gain moves only
        // under the second.
        // K-weighting gives a 997 Hz tone +0.691 dB, so its mean square is at -49.65 dB.
        EXPECT_EQ(loudness_after(spec, -50.341, 5.0).second, 0.0);
        EXPECT_GT(loudness_after(spec.with_reference_db(0.0), -50.341, 5.0).second, 1.0);
        std::printf("[ measured ] agc %s: K-weighted, a tone 10 dB under -23 LUFS reads %.3f LUFS after 30 s; with "
                    "the reference at 0, %.3f\n",
                    sizeof(sample) == 4 ? "float" : "double", at_target, unreferenced);
    }

    // ---- The example's strips: examples/leveling.h ----

    /// One of a programme's four materials, mono, at 48 kHz and of unit scale: 0 steady noise; 1
    /// dialogue, the speech-like bursts 34 dB over their room; 2 music, a pad that swells by 3 dB
    /// twice a minute under two hits a second 12 dB over it; 3 effects, a slam every 2.5 s that
    /// dies away in 120 ms, 45 dB over the room.
    std::vector<double> material(int which, double seconds) {
        if (which == 1) {
            return speech_at(seconds, 0.0, 5.0, -34.0, 23).x;
        }
        noise               r(23);
        const auto          frames = static_cast<std::size_t>(seconds * 48000.0);
        std::vector<double> x(frames);
        for (std::size_t i = 0; i < frames; ++i) {
            const double t = static_cast<double>(i) / 48000.0;
            double       a = 1.0;
            if (which == 2) {
                a = amp(3.0 * std::sin(2.0 * k_pi * t / 30.0)) + amp(12.0) * std::exp(-std::fmod(t, 0.5) / 0.04);
            }
            else if (which == 3) {
                a = std::exp(-std::fmod(t, 2.5) / 0.12) + amp(-45.0);
            }
            x[i] = a * r.white();
        }
        return x;
    }

    /// The integrated loudness of a stereo signal from frame `from` on, LUFS, by the example's meter.
    double integrated_lufs(const std::vector<float>& y, std::size_t from) {
        const auto meter = example::loudness_t::from_table(example::k_weighting_48k, {1.0f, 1.0f});
        auto       st    = std::make_unique<example::loudness_t::state>(); // at rest: all zero
        meter.analyze(*st, catenae::span<const float>(y.data() + 2 * from, y.size() - 2 * from));
        return static_cast<double>(example::loudness_t::lufs(meter.result(*st).integrated));
    }

    using programme_weighting_q31_t = catenae::biquad<catenae::q4_27, 2, 2>;
    using programme_agc_q31_t       = catenae::agc<catenae::q31, 2, programme_weighting_q31_t>;

    /// The programme's strip in q31: the example's spec, its leveler K-weighted in Q4.27 over the
    /// detector's copy, then the example's ceiling in q31.
    auto programme_strip_q31() {
        const programme_weighting_q31_t weighting{
            *catenae::k_weighting_design<catenae::q4_27>::from_spec(catenae::loudness_spec{48000.0})};
        return *programme_agc_q31_t::from_spec(example::programme_spec, weighting)
               | catenae::limiter<catenae::q31, 2, 48>{example::ceiling_design_q31};
    }

    /// `in` through the programme's strip: the example's in float, or the same in q31, its input
    /// rounded to Q31 and its output read back as float.
    std::vector<float> leveled(const std::vector<float>& in, bool q31) {
        std::vector<float> out(in.size());
        if (!q31) {
            auto memory = std::make_unique<catenae::memory_of<example::programme_strip_t>>();
            example::programme_strip.reset(memory->state);
            EXPECT_EQ(example::programme_strip.process(*memory, in, out), in.size() / 2);
            return out;
        }
        const auto strip      = programme_strip_q31();
        using channel_strip_t = decltype(strip);
        std::vector<word_of<catenae::q31>> x(in.size());
        std::vector<word_of<catenae::q31>> y(in.size());
        std::transform(in.begin(), in.end(), x.begin(),
                       [](float v) { return to<catenae::q31>(static_cast<double>(v)); });
        auto memory = std::make_unique<catenae::memory_of<channel_strip_t>>();
        strip.reset(memory->state);
        EXPECT_EQ(strip.process(*memory, x, y), in.size() / 2);
        std::transform(y.begin(), y.end(), out.begin(),
                       [](word_of<catenae::q31> v) { return static_cast<float>(value_of<catenae::q31>(v)); });
        return out;
    }

    /// The bursts fed at -16 LUFS: their largest sample, and the samples q31 clips where they
    /// enter, the requirement's figure and count.
    void expect_the_bursts_clip_in_q31(const std::vector<float>& in) {
        double peak    = 0.0;
        long   clipped = 0;
        for (const float v : in) {
            const double exact = static_cast<double>(v);
            peak               = std::max(peak, std::fabs(exact));
            clipped += std::fabs(value_of<catenae::q31>(to<catenae::q31>(exact)) - exact) > 0x1p-31 ? 1 : 0;
        }
        std::printf("[ measured ] agc, the example's programme: the bursts fed at -16 LUFS reach %.3f of "
                    "full scale, %ld samples past it\n",
                    peak, clipped);
        EXPECT_NEAR(peak, 1.23, 0.005);
        EXPECT_EQ(clipped, 610);
    }


    // @relation(CAT-AGC-041, scope=function)
    TEST(agc, AProgrammesMaterialsComeOutAtTheirOwnLoudness) {
        // The programme's strip over four materials of 120 s each, fed at -30, -23 and -16 LUFS:
        // the integrated loudness of the last 60 s out, less the target of -23 LUFS, in float and
        // in q31. The bursts fed at -16 LUFS reach 1.23: q31 clips 610 of their samples where they
        // enter, and reads them 0.03 LU lower.
        constexpr double      seconds    = 120.0;
        constexpr std::size_t from       = 60 * 48000;
        const double          fed[3]     = {-30.0, -23.0, -16.0};
        const double          pins[3][4] = {{0.00, +0.38, -0.26, +0.48}, // steady, dialogue, music, effects
                                            {0.00, +1.00, -0.26, +0.91},
                                            {0.00, +3.06, -0.26, +1.99}};
        double                low[3]     = {1e9, 1e9, 1e9};
        double                high[3]    = {-1e9, -1e9, -1e9};
        for (int which = 0; which < 4; ++which) {
            const std::vector<double> x = material(which, seconds);
            std::vector<float>        unit(2 * x.size());
            for (std::size_t i = 0; i < x.size(); ++i) {
                unit[2 * i]     = static_cast<float>(x[i]);
                unit[2 * i + 1] = static_cast<float>(x[i]);
            }
            const double unit_lufs = integrated_lufs(unit, from);
            for (int k = 0; k < 3; ++k) {
                const double       scale = amp(fed[k] - unit_lufs);
                std::vector<float> in(unit.size());
                for (std::size_t i = 0; i < x.size(); ++i) {
                    in[2 * i]     = static_cast<float>(scale * x[i]);
                    in[2 * i + 1] = in[2 * i];
                }
                if (which == 1 && k == 2) {
                    expect_the_bursts_clip_in_q31(in);
                }
                for (const bool q31 : {false, true}) {
                    const double off = integrated_lufs(leveled(in, q31), from) + 23.0;
                    std::printf("[ measured ] agc, the example's programme in %s: material %d fed at %.0f LUFS "
                                "(%.2f) leaves %+.2f LU off the target\n",
                                q31 ? "q31" : "float", which, fed[k], integrated_lufs(in, from), off);
                    EXPECT_NEAR(off, pins[k][which], 0.05) << which << " at " << fed[k] << (q31 ? " in q31" : "");
                    // The requirement's figures to their last digit: float's, and q31's for the bursts
                    // fed at -16 LUFS.
                    const bool   bursts_loud = which == 1 && k == 2;
                    const double digit       = (!q31 || bursts_loud) ? 0.005 : 0.05;
                    EXPECT_NEAR(off, (q31 && bursts_loud) ? 3.03 : pins[k][which], digit) << which << " at " << fed[k];
                    low[k]  = std::min(low[k], off);
                    high[k] = std::max(high[k], off);
                }
            }
        }
        std::printf("[ measured ] agc, the example's programme: the materials' spread %.2f, %.2f and %.2f LU at -30, "
                    "-23 and -16 LUFS\n",
                    high[0] - low[0], high[1] - low[1], high[2] - low[2]);
    }

    // @relation(CAT-AGC-036, scope=function)
    TEST(agc, TheMicrophonesLimiterHoldsItsCeilingAtAnOnset) {
        // The microphone's strip: a quiet passage until the gain is near its most, then a step of 40
        // dB. The leveler alone would leave the step over full scale; the strip leaves no sample
        // past the limiter's ceiling, in float and in q31, where the strip runs in Q4.27 between two
        // converts.
        auto memory = std::make_unique<catenae::memory_of<example::microphone_strip_t>>();
        auto fixed  = std::make_unique<catenae::memory_of<example::microphone_strip_q31_t>>();
        example::microphone_strip.reset(memory->state);
        example::microphone_strip_q31.reset(fixed->state);
        noise                              s(29);
        std::vector<float>                 x(4800);
        std::vector<word_of<catenae::q31>> w(4800);
        double                             held       = 0.0;
        double                             held_fixed = 0.0;
        double                             peak       = 0.0;
        word_of<catenae::q31>              peak_fixed = 0;
        for (std::size_t at = 0; at < std::size_t{70} * 48000; at += x.size()) {
            const double level = at < std::size_t{60} * 48000 ? -46.0 : -6.0;
            if (at == std::size_t{60} * 48000) {
                const auto& leveler =
                    example::microphone_strip_t::stage_state<example::microphone_agc_t>(memory->state);
                held = 20.0 * std::log10(static_cast<double>(leveler.applied));
                const auto& fixed_leveler =
                    example::microphone_strip_q31_t::stage_state<example::microphone_agc_q4_27_t>(fixed->state);
                held_fixed = 20.0 * std::log10(std::ldexp(static_cast<double>(fixed_leveler.applied), -27));
            }
            for (std::size_t i = 0; i < x.size(); ++i) {
                const double v = amp(level) * s.white();
                x[i]           = static_cast<float>(v);
                w[i]           = to<catenae::q31>(v);
            }
            ASSERT_EQ(example::microphone_strip.process(*memory, x, x), x.size());
            ASSERT_EQ(example::microphone_strip_q31.process(*fixed, w, w), w.size());
            if (at >= std::size_t{60} * 48000) {
                for (std::size_t i = 0; i < x.size(); ++i) {
                    peak       = std::max(peak, std::fabs(static_cast<double>(x[i])));
                    peak_fixed = std::max(peak_fixed, w[i] < 0 ? -w[i] : w[i]);
                }
            }
        }
        const double ceiling = static_cast<double>(example::ceiling_design.numbers().ceiling);
        // In q31 the ceiling is Q4.27's word, exactly a word of Q31 sixteen times it.
        const word_of<catenae::q31> ceiling_fixed = example::ceiling_design_q4_27.numbers().ceiling * 16;
        EXPECT_GT(-6.0 + held, 15.0); // the leveler's output at the step, dB re full scale, before it falls
        EXPECT_LE(peak, ceiling);
        EXPECT_NEAR(held_fixed, held, 0.01);
        EXPECT_LE(peak_fixed, ceiling_fixed);
        std::printf("[ measured ] agc, the example's microphone: a 40 dB step meets %+.2f dB of gain; the largest "
                    "sample after it %.6f, the ceiling %.6f\n",
                    held, peak, ceiling);
        std::printf("[ measured ] agc, the example's microphone in q31: a 40 dB step meets %+.2f dB of gain; the "
                    "largest sample after it %.6f, the ceiling %.6f\n",
                    held_fixed, value_of<catenae::q31>(peak_fixed), value_of<catenae::q31>(ceiling_fixed));
    }

#endif

} // namespace
