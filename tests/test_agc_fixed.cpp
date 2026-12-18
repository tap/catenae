/// @file test_agc_fixed.cpp
/// @brief agc in q15, q31 and Q4.27 (include/catenae/agc.h): its integer equations against a model
/// written again from its requirements in 128-bit arithmetic, its rests and its times, beside the
/// double stage, and its limits.
//
// Copyright 2026 Timothy Place
//
// The model computes each definition as it is written, a floor of a sum, in two 64-bit words, where
// the stage takes the complement's form in 32 by 32-bit products: the two agree only if the
// stage's rearrangement is exact. The rows that run millions of frames are the hosted legs'
// (CATENAE_TEST_EMULATED), as the float battery's are.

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
#include <vector>

#include <gtest/gtest.h>

#include "catenae/agc.h"
#include "catenae/biquad.h"
#include "catenae/convert.h"
#include "catenae/limiter.h"
#include "catenae/loudness_design.h"
#include "catenae/loudness_meter.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "dynamics_tables.h"
#include "leveling_tables.h"

namespace {

    template <typename T>
    class agc_fixed : public ::testing::Test {};

    using fixed_formats = ::testing::Types<catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(agc_fixed, fixed_formats, ); // the empty name generator: Clang asks for the third argument

    using catenae::agc_spec;
    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using i32 = std::int32_t;
    using i64 = std::int64_t;
    using u32 = std::uint32_t;
    using u64 = std::uint64_t;

    template <typename S>
    using word = catenae::storage_t<S>;

    constexpr double k_bit_db = 6.0205999132796239042747778944899; // 20 log10 2: a bit of amplitude in dB
    constexpr double k_db     = 8.6858896380650365530225783783321; // 20 / ln 10: nepers to dB
    constexpr i32    k_one    = 16777216;                          // a bit in Q7.24
    constexpr i32    k_unity  = 134217728;                         // 1 in Q4.27
    constexpr u64    k_low    = 0xFFFFFFFFu;
    constexpr u64    k_2_32   = u64{1} << 32u;

    double amp(double db) {
        return std::pow(10.0, db / 20.0);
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

    /// A gain whose means are instant: the power is the mean, so a row pins the gain alone.
    constexpr agc_spec instant_means(double attack, double release) {
        return short_times()
            .with_integration_frames(0.0)
            .with_gate_frames(0.0)
            .with_attack_frames(attack)
            .with_release_frames(release);
    }

    template <typename S>
    const char* name_of() {
        return std::is_same<S, q15>::value ? "q15" : (std::is_same<S, q31>::value ? "q31" : "Q4.27");
    }

    /// A value in full scales as S's word, rounded to nearest and saturated.
    template <typename S>
    word<S> raw(double v) {
        constexpr int f      = catenae::format_traits<S>::fraction_bits;
        const double  scaled = std::nearbyint(std::ldexp(v, f));
        const double  hi     = static_cast<double>(std::numeric_limits<word<S>>::max());
        const double  lo     = static_cast<double>(std::numeric_limits<word<S>>::min());
        return static_cast<word<S>>(std::min(std::max(scaled, lo), hi));
    }

    /// S's word as a value in full scales.
    template <typename S>
    double value(word<S> x) {
        return std::ldexp(static_cast<double>(x), -catenae::format_traits<S>::fraction_bits);
    }

    /// A gain in Q7.24 bits, in dB.
    double gain_db(i32 g) {
        return static_cast<double>(g) / static_cast<double>(k_one) * k_bit_db;
    }

    /// ceil(log2 n), written again.
    constexpr int ceil_log2(std::size_t n) {
        int b = 0;
        while ((std::size_t{1} << static_cast<unsigned>(b)) < n) {
            ++b;
        }
        return b;
    }

    // ---- 128-bit arithmetic in two words, on every compiler ----

    /// A signed 128-bit value in two's complement.
    struct wide {
        u64 hi;
        u64 lo;
    };

    /// a x b exactly.
    wide product(u64 a, u64 b) {
        const u64 a0     = a & k_low;
        const u64 a1     = a >> 32u;
        const u64 b0     = b & k_low;
        const u64 b1     = b >> 32u;
        const u64 p00    = a0 * b0;
        const u64 p01    = a0 * b1;
        const u64 p10    = a1 * b0;
        const u64 middle = (p00 >> 32u) + (p01 & k_low) + (p10 & k_low);
        return {a1 * b1 + (p01 >> 32u) + (p10 >> 32u) + (middle >> 32u), (middle << 32u) | (p00 & k_low)};
    }

    wide negated(wide x) {
        const u64 lo = ~x.lo + 1u;
        return {~x.hi + (lo == 0u ? 1u : 0u), lo};
    }

    wide plus(wide x, wide y) {
        const u64 lo = x.lo + y.lo;
        return {x.hi + y.hi + (lo < x.lo ? 1u : 0u), lo};
    }

    wide plus(wide x, u64 y) {
        return plus(x, wide{0u, y});
    }

    /// d x a, d signed and a at most 2^32.
    wide signed_product(i64 d, u64 a) {
        const u64  magnitude = d < 0 ? 0u - static_cast<u64>(d) : static_cast<u64>(d);
        const wide p         = product(magnitude, a);
        return d < 0 ? negated(p) : p;
    }

    /// floor(x / 2^32), which the callers keep inside an int64.
    i64 floor_32(wide x) {
        return static_cast<i64>((x.hi << 32u) | (x.lo >> 32u));
    }

    /// x less 2^32 floor(x / 2^32).
    u32 remainder_32(wide x) {
        return static_cast<u32>(x.lo & k_low);
    }

    /// floor(x / 2^s) of an x at or above 0, s in [1, 63], which the callers keep inside 64 bits.
    u64 floor_by(wide x, unsigned s) {
        return (x.hi << (64u - s)) | (x.lo >> s);
    }

    /// floor(v / 2^bits) of a signed v, written as a division.
    i64 floor_div(i64 v, i64 d) {
        return v >= 0 ? v / d : -((d - 1 - v) / d);
    }

    // ---- The requirements' equations, CAT-AGC-042 to 048, written again ----

    /// A sample's copy (CAT-AGC-042).
    template <typename S>
    i32 copy_of(word<S> x) {
        if constexpr (std::is_same<S, q15>::value) {
            return static_cast<i32>(x) * 4096;
        }
        else if constexpr (std::is_same<S, q31>::value) {
            return static_cast<i32>(floor_div(static_cast<i64>(x) + 8, 16));
        }
        else {
            return x;
        }
    }

    /// A sample times the gain applied (CAT-AGC-048).
    template <typename S>
    word<S> output_of(word<S> x, i32 applied) {
        const i64 v  = floor_div(static_cast<i64>(x) * applied + (i64{1} << 26u), k_unity);
        const i64 hi = std::numeric_limits<word<S>>::max();
        const i64 lo = std::numeric_limits<word<S>>::min();
        return static_cast<word<S>>(std::min(std::max(v, lo), hi));
    }

    /// One one-pole's step with its carry, by the definition (CAT-AGC-043, 044): y + floor((a (x -
    /// y) + r) / 2^32), a = 2^32 less the coefficient.
    u64 one_pole(u64 y, u32& r, u64 x, u32 coefficient) {
        const wide t = plus(signed_product(static_cast<i64>(x) - static_cast<i64>(y), k_2_32 - coefficient), r);
        r            = remainder_32(t);
        return static_cast<u64>(static_cast<i64>(y) + floor_32(t));
    }

    /// The gain's step with its carry, by the definition (CAT-AGC-047).
    i32 gain_step(i32 g, u32& e, i32 d, u32 coefficient) {
        const wide t = plus(signed_product(static_cast<i64>(d) - g, k_2_32 - coefficient), e);
        e            = remainder_32(t);
        return static_cast<i32>(g + floor_32(t));
    }

    /// log2(m) in Q7.24 (CAT-AGC-046): the 32 bits from m's leading one, and their place.
    i64 log2_of(u64 m) {
        int place = 63;
        while (((m >> static_cast<unsigned>(place)) & 1u) == 0u) {
            --place;
        }
        const u32 top = place >= 31 ? static_cast<u32>(m >> static_cast<unsigned>(place - 31))
                                    : static_cast<u32>(m << static_cast<unsigned>(31 - place));
        return static_cast<i64>(catenae::log2_q7_24(top)) + static_cast<i64>(place - 31) * k_one;
    }

    /// The model of one stage over `Ch` channels.
    template <std::size_t Ch>
    struct model {
        static constexpr int      places     = ceil_log2(Ch);
        static constexpr int      power_bits = 52 - places; // P
        static constexpr unsigned shift      = 16u + static_cast<unsigned>(places);

        catenae::agc_numbers<i32, Ch> n;
        u64                           q     = 0;
        u64                           m     = 0;
        u32                           rq    = 0;
        u32                           rm    = 0;
        i32                           g     = 0;
        u32                           e     = 0;
        i32                           a     = k_unity;
        std::size_t                   moved = 0;

        /// A frame's power of copies x (CAT-AGC-042).
        u64 power(const i32* x) const {
            wide sum{0u, 0u};
            for (std::size_t c = 0; c < Ch; ++c) {
                const auto square = static_cast<u64>(static_cast<i64>(x[c]) * x[c]);
                sum               = plus(sum, product(square, n.weights[c]));
            }
            return floor_by(sum, shift);
        }

        /// The level of m in Q7.24 (CAT-AGC-046).
        static i32 level_of(u64 m) {
            return static_cast<i32>(floor_div(log2_of(m) - static_cast<i64>(power_bits) * k_one, 2));
        }

        /// The gain m asks for (CAT-AGC-046).
        i32 asked(u64 mean) const {
            const i64 d = static_cast<i64>(n.target) - level_of(mean);
            return static_cast<i32>(std::min<i64>(std::max<i64>(d, n.min_gain), n.max_gain));
        }

        /// One frame of copies x.
        void detect(const i32* x) {
            const u64 p = power(x);
            q           = one_pole(q, rq, p, n.gate_coefficient);
            m           = one_pole(m, rm, p, n.mean_coefficient);
            if (q < n.gate || m < n.gate) {
                return;
            }
            ++moved;
            const i32 d = asked(m);
            g           = gain_step(g, e, d, d < g ? n.attack_coefficient : n.release_coefficient);
            a           = catenae::exp2_q4_27(g);
        }
    };

    /// The model's values against a state's, bit for bit.
    template <std::size_t Ch, typename State>
    ::testing::AssertionResult state_is_model(const State& st, const model<Ch>& md) {
        if (st.envelope == md.q && st.mean == md.m && st.envelope_carry == md.rq && st.mean_carry == md.rm
            && st.gain == md.g && st.carry == md.e && st.applied == md.a) {
            return ::testing::AssertionSuccess();
        }
        return ::testing::AssertionFailure()
               << "state (" << st.envelope << ", " << st.mean << ", " << st.envelope_carry << ", " << st.mean_carry
               << ", " << st.gain << ", " << st.carry << ", " << st.applied << ") against the model's (" << md.q << ", "
               << md.m << ", " << md.rq << ", " << md.rm << ", " << md.g << ", " << md.e << ", " << md.a << ")";
    }

    /// Deterministic draws: noise of unit power, and 64-bit words.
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

        /// A 32-bit word.
        u32 word32() {
            return m_signal.next<u32>();
        }

        /// A 64-bit word.
        u64 word64() {
            const u64 hi = word32();
            return (hi << 32u) | word32();
        }

      private:
        catenae_test::signal m_signal;
    };

    /// Bursts of noise at each level in turn, `length` frames each, `gap` frames of silence after
    /// each, every channel its own noise; values in full scales.
    std::vector<double> bursts(std::size_t ch, std::initializer_list<double> levels_db, std::size_t length,
                               std::size_t gap, std::uint32_t seed) {
        noise               s(seed);
        std::vector<double> x;
        for (const double db : levels_db) {
            for (std::size_t i = 0; i < length * ch; ++i) {
                x.push_back(amp(db) * s.white());
            }
            x.insert(x.end(), gap * ch, 0.0);
        }
        return x;
    }

    /// Values in full scales as S's words.
    template <typename S>
    std::vector<word<S>> words(const std::vector<double>& x) {
        std::vector<word<S>> y(x.size());
        std::transform(x.begin(), x.end(), y.begin(), [](double v) { return raw<S>(v); });
        return y;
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

        double gain_db() const {
            if constexpr (std::is_same<value_type, float>::value || std::is_same<value_type, double>::value) {
                return static_cast<double>(st.gain) * k_db;
            }
            else {
                return ::gain_db(st.gain);
            }
        }
    };

    /// K-weighting in Q4.27 over `Ch` channels, at 48 kHz.
    template <std::size_t Ch>
    catenae::biquad<q4_27, Ch, 2> k_weighting() {
        return catenae::biquad<q4_27, Ch, 2>{
            *catenae::k_weighting_design<q4_27>::from_spec(catenae::loudness_spec{48000.0})};
    }

    /// tau_q of a coefficient: the time its step runs, frames.
    double tau_q(u32 coefficient) {
        return -1.0 / std::log(static_cast<double>(coefficient) / 4294967296.0);
    }

    // ---- The equations ----

    /// The stage over `x` frame by frame against the model, with the weighting's own copy feeding
    /// the model where there is one.
    template <typename S, std::size_t Ch, typename Stage, typename Weighting>
    void runs_as_its_model(const Stage& stage, const Weighting* weighting, const std::vector<word<S>>& x) {
        running<Stage> r(stage);
        model<Ch>      md{stage.design().numbers()};
        // The model's weighting: a stage of the same configuration, from its own reset.
        using held_w = std::conditional_t<std::is_same<Weighting, catenae::unweighted>::value,
                                          catenae::biquad<q4_27, Ch, 1>, Weighting>;
        std::unique_ptr<running<held_w>> w;
        if constexpr (!std::is_same<Weighting, catenae::unweighted>::value) {
            w = std::make_unique<running<held_w>>(*weighting);
        }
        std::vector<word<S>> y(x.size());
        for (std::size_t f = 0; f < x.size() / Ch; ++f) {
            std::array<i32, Ch> copy{};
            for (std::size_t c = 0; c < Ch; ++c) {
                copy[c] = copy_of<S>(x[f * Ch + c]);
            }
            if (w) {
                w->run(copy.data(), copy.data(), 1);
            }
            md.detect(copy.data());
            ASSERT_EQ(r.run(x.data() + f * Ch, y.data() + f * Ch, 1), 1u);
            ASSERT_TRUE(state_is_model(r.st, md)) << name_of<S>() << " at frame " << f;
            for (std::size_t c = 0; c < Ch; ++c) {
                ASSERT_EQ(y[f * Ch + c], output_of<S>(x[f * Ch + c], md.a)) << name_of<S>() << " at frame " << f;
            }
        }
        EXPECT_GT(md.moved, x.size() / Ch / 4);
    }

    /// Every level from under the gate to full scale and a little past what q15 holds, with
    /// silences, at the equations' times, in two channels.
    template <typename S>
    std::vector<word<S>> equations_input() {
        return words<S>(bursts(2, {-70.0, -30.0, -10.0, -40.0, 0.0, -75.0, -20.0, -3.0}, 1500, 500, 10));
    }

    // @relation(CAT-AGC-042, CAT-AGC-043, CAT-AGC-044, CAT-AGC-045, CAT-AGC-046, CAT-AGC-047, scope=function)
    TYPED_TEST(agc_fixed, TheStageIsItsEquations) {
        using sample = TypeParam;
        // The second channel weighed a half.
        const std::vector<word<sample>> x     = equations_input<sample>();
        const auto                      plain = catenae::agc<sample, 2>::from_spec(short_times(), {1.0, 0.5});
        ASSERT_TRUE(plain.has_value());
        runs_as_its_model<sample, 2>(*plain, static_cast<const catenae::unweighted*>(nullptr), x);
        // Five channels, so the power's shift is 19 and P 49.
        const std::vector<word<sample>> five = words<sample>(bursts(5, {-30.0, -60.0, -5.0}, 800, 200, 12));
        const auto more = catenae::agc<sample, 5>::from_spec(short_times(), {1.0, 1.0, 1.0, 1.41, 1.41});
        ASSERT_TRUE(more.has_value());
        runs_as_its_model<sample, 5>(*more, static_cast<const catenae::unweighted*>(nullptr), five);
    }

    // @relation(CAT-AGC-048, CAT-AGC-053, CAT-AGC-007, CAT-AGC-008, scope=function)
    TYPED_TEST(agc_fixed, TheWeightedStageIsItsEquations) {
        using sample = TypeParam;
        // K-weighted in Q4.27 over the detector's copy, the second channel weighed a half.
        using kw            = catenae::biquad<q4_27, 2, 2>;
        const kw   k        = k_weighting<2>();
        const auto weighted = catenae::agc<sample, 2, kw>::from_spec(short_times(), {1.0, 0.5}, k);
        ASSERT_TRUE(weighted.has_value());
        runs_as_its_model<sample, 2>(*weighted, &k, equations_input<sample>());
    }

    /// Every q15 sample, and many q31 ones, through convert<S, q4_27> and through the copy.
    template <typename S>
    void copy_is_converts_bits() {
        using convert_t = catenae::convert<S, q4_27, 1>;
        const convert_t      converter{};
        noise                s(31);
        std::vector<word<S>> x;
        if constexpr (std::is_same<S, q15>::value) {
            for (i32 v = -32768; v <= 32767; ++v) {
                x.push_back(static_cast<word<S>>(v));
            }
        }
        else {
            for (std::size_t i = 0; i < 65536; ++i) {
                x.push_back(static_cast<word<S>>(s.word32()));
            }
            x.push_back(std::numeric_limits<word<S>>::max());
            x.push_back(std::numeric_limits<word<S>>::min());
        }
        std::vector<i32>              y(x.size());
        typename convert_t::state     st{};
        typename convert_t::workspace ws{};
        ASSERT_EQ(converter.run(st, ws, catenae::span<const word<S>>(x.data(), x.size()),
                                catenae::span<i32>(y.data(), y.size())),
                  x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            ASSERT_EQ(catenae::detail::agc_copy<S>(x[i]), y[i]) << i;
            ASSERT_EQ(copy_of<S>(x[i]), y[i]) << i;
        }
    }

    // @relation(CAT-AGC-042, scope=function)
    TYPED_TEST(agc_fixed, TheCopyIsConvertsBits) {
        using sample = TypeParam;
        if constexpr (std::is_same<sample, q4_27>::value) {
            for (const i32 v :
                 std::array<i32, 5>{std::numeric_limits<i32>::min(), -1, 0, 1, std::numeric_limits<i32>::max()}) {
                EXPECT_EQ(catenae::detail::agc_copy<sample>(v), v);
            }
        }
        else {
            copy_is_converts_bits<sample>();
        }
    }

    // The one-pole and the gain's step in the complement's form against the definition in 128-bit
    // arithmetic, over random values across their whole ranges: no step differs, and none passes
    // what it moves toward.
    // @relation(CAT-AGC-043, CAT-AGC-044, CAT-AGC-047, CAT-AGC-007, scope=function)
    TEST(agc_fixed, TheStepsAreTheirDefinitions) {
        noise s(41);
#ifdef CATENAE_TEST_EMULATED
        constexpr std::size_t count = 20000;
#else
        constexpr std::size_t count = 400000;
#endif
        const u64 below_62 = (u64{1} << 62u) - 1u;
        for (std::size_t i = 0; i < count; ++i) {
            // Half the draws at a few bits apart, half across the range, and coefficients at their
            // edges among them.
            const u64 x  = s.word64() & below_62;
            const u64 y  = (i & 1u) != 0u ? (x ^ (s.word64() & 0xFFFFu)) & below_62 : s.word64() & below_62;
            const u32 r  = s.word32();
            const u32 k  = i % 7u == 0u ? 0u : (i % 7u == 1u ? 0xFFFFFFFFu : s.word32());
            u64       ys = y;
            u32       rs = r;
            u32       rm = r;
            const u64 ym = one_pole(y, rm, x, k);
            catenae::detail::agc_one_pole(ys, rs, x, k);
            ASSERT_EQ(ys, ym) << x << " " << y << " " << r << " " << k;
            ASSERT_EQ(rs, rm);
            ASSERT_TRUE(std::min(x, y) <= ys && ys <= std::max(x, y));
        }
        // The gain: every value a design or a gain outside new limits can hold, from -200 dB to 4 bits.
        const i64 lowest = -557327052;
        const i64 span   = 557327052 + 67108864;
        for (std::size_t i = 0; i < count; ++i) {
            const auto g  = static_cast<i32>(lowest + static_cast<i64>(s.word64() % static_cast<u64>(span)));
            const auto d  = (i & 1u) != 0u
                                ? g + static_cast<i32>(s.word32() & 0xFFFu) - 2048
                                : static_cast<i32>(lowest + static_cast<i64>(s.word64() % static_cast<u64>(span)));
            const u32  e  = s.word32();
            const u32  k  = i % 7u == 0u ? 0u : (i % 7u == 1u ? 0xFFFFFFFFu : s.word32());
            i32        gs = g;
            u32        es = e;
            u32        em = e;
            const i32  gm = gain_step(g, em, d, k);
            catenae::detail::agc_gain_step(gs, es, d, k);
            ASSERT_EQ(gs, gm) << g << " " << d << " " << e << " " << k;
            ASSERT_EQ(es, em);
            ASSERT_TRUE(std::min(g, d) <= gs && gs <= std::max(g, d));
        }
    }

    /// The power of `Ch` channels at Q4.27's largest sample and Q2.14's largest weight, and of
    /// random frames, against the model.
    template <std::size_t Ch>
    void the_power_holds(noise& s, std::size_t frames) {
        model<Ch>           md{};
        std::array<i32, Ch> x{};
        for (std::size_t c = 0; c < Ch; ++c) {
            md.n.weights[c] = 65535u;
            x[c]            = std::numeric_limits<i32>::min();
        }
        const u64 largest = catenae::detail::agc_power_fixed<q4_27, Ch>(x.data(), md.n.weights);
        EXPECT_EQ(largest, md.power(x.data())) << Ch;
        EXPECT_LT(largest, u64{1} << 62u) << Ch;
        for (std::size_t f = 0; f < frames; ++f) {
            for (std::size_t c = 0; c < Ch; ++c) {
                md.n.weights[c] = static_cast<std::uint16_t>(s.word32());
                // Every scale from a few bits to the word's.
                x[c] = static_cast<i32>(s.word32()) / (i32{1} << (s.word32() % 31u));
            }
            ASSERT_EQ((catenae::detail::agc_power_fixed<q4_27, Ch>(x.data(), md.n.weights)), md.power(x.data()))
                << Ch << " at " << f;
        }
        const unsigned long channels = Ch;
        std::printf("[ measured ] agc fixed point, %lu channels: the largest power 2^%.4f, P %d\n", channels,
                    std::log2(static_cast<double>(largest)), model<Ch>::power_bits);
    }

    // @relation(CAT-AGC-042, scope=function)
    TEST(agc_fixed, ThePowerIsExactAndBelow2To62) {
        noise s(43);
#ifdef CATENAE_TEST_EMULATED
        constexpr std::size_t frames = 4000;
#else
        constexpr std::size_t frames = 200000;
#endif
        the_power_holds<1>(s, frames);
        the_power_holds<2>(s, frames);
        the_power_holds<3>(s, frames);
        the_power_holds<5>(s, frames);
        the_power_holds<8>(s, frames);
        the_power_holds<16>(s, frames);
        // Sixteen channels each under a unit, summed above a gate of 3 units: floored once, the
        // power counts them.
        model<16>           md{};
        std::array<i32, 16> x{};
        for (std::size_t c = 0; c < 16; ++c) {
            md.n.weights[c] = 16384u;
            x[c]            = 1000; // 1000^2 x 2^14 / 2^20 = 15625 units of 2^-48: each channel well over a unit
        }
        EXPECT_EQ((catenae::detail::agc_power_fixed<q4_27, 16>(x.data(), md.n.weights)), 16u * 15625u);
        for (std::size_t c = 0; c < 16; ++c) {
            x[c] = 5; // 25 x 2^14 / 2^20 = 0.39 units each, 6.25 summed
        }
        EXPECT_EQ((catenae::detail::agc_power_fixed<q4_27, 16>(x.data(), md.n.weights)), 6u);
    }

    // @relation(CAT-AGC-011, CAT-AGC-050, scope=function)
    TYPED_TEST(agc_fixed, TheHarnessHolds) {
        using sample     = TypeParam;
        const auto plain = catenae::agc<sample, 2>::from_spec(short_times(), {1.0, 0.5});
        ASSERT_TRUE(plain.has_value());
        EXPECT_TRUE(catenae_test::reset_ignores_storage(*plain));
        EXPECT_TRUE(catenae_test::counts_are_exact(*plain));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(*plain, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(*plain));
        using kw         = catenae::biquad<q4_27, 2, 2>;
        const auto seven = catenae::agc<sample, 2, kw, 7>::from_spec(short_times(), k_weighting<2>());
        ASSERT_TRUE(seven.has_value());
        EXPECT_TRUE(catenae_test::reset_ignores_storage(*seven));
        EXPECT_TRUE(catenae_test::counts_are_exact(*seven));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(*seven));
    }

    /// The output of `stage` over `x` in calls of the sizes `seed` draws, in place or not.
    template <typename Stage, typename T>
    std::vector<T> output_of(const Stage& stage, const std::vector<T>& x, std::uint32_t seed, bool in_place) {
        constexpr std::size_t ch = running<Stage>::channels;
        running<Stage>        r(stage);
        noise                 s(seed);
        std::vector<T>        y(x.size());
        std::vector<T>        in = x;
        for (std::size_t at = 0; at < x.size() / ch;) {
            const std::size_t n = std::min(static_cast<std::size_t>(s.unit() * 200.0), x.size() / ch - at);
            if (in_place) {
                r.run(in.data() + at * ch, in.data() + at * ch, n);
            }
            else {
                r.run(in.data() + at * ch, y.data() + at * ch, n);
            }
            at += n;
        }
        return in_place ? in : y;
    }

    // @relation(CAT-AGC-011, scope=function)
    TYPED_TEST(agc_fixed, AnyDivisionIntoCallsAtAnyBlockInPlaceOrNot) {
        using sample                       = TypeParam;
        using kw                           = catenae::biquad<q4_27, 2, 2>;
        const std::vector<word<sample>> x  = words<sample>(bursts(2, {-30.0, -60.0, -10.0, -45.0}, 900, 300, 5));
        const auto                      a  = catenae::agc<sample, 2>::from_spec(short_times());
        const auto                      b1 = catenae::agc<sample, 2, kw, 1>::from_spec(short_times(), k_weighting<2>());
        const auto                      b7 = catenae::agc<sample, 2, kw, 7>::from_spec(short_times(), k_weighting<2>());
        const auto                      b  = catenae::agc<sample, 2, kw>::from_spec(short_times(), k_weighting<2>());
        ASSERT_TRUE(a.has_value() && b1.has_value() && b7.has_value() && b.has_value());
        const std::vector<word<sample>> plain = output_of(*a, x, 1, false);
        EXPECT_TRUE(catenae_test::bit_equal(plain, output_of(*a, x, 2, true)));
        const std::vector<word<sample>> weighed = output_of(*b, x, 3, false);
        EXPECT_FALSE(catenae_test::bit_equal(plain, weighed));
        EXPECT_TRUE(catenae_test::bit_equal(weighed, output_of(*b, x, 4, true)));
        EXPECT_TRUE(catenae_test::bit_equal(weighed, output_of(*b1, x, 5, true)));
        EXPECT_TRUE(catenae_test::bit_equal(weighed, output_of(*b7, x, 6, false)));
    }

    // @relation(CAT-AGC-050, scope=function)
    TYPED_TEST(agc_fixed, ResetIsRest) {
        using sample = TypeParam;
        using kw     = catenae::biquad<q4_27, 2, 2>;
        for (const int garbage : {0x00, 0xA5, 0xFF}) {
            const auto stage = catenae::agc<sample, 2, kw>::from_spec(short_times(), k_weighting<2>());
            typename catenae::agc<sample, 2, kw>::state st;
            std::memset(&st, garbage, sizeof st);
            stage->reset(st);
            EXPECT_EQ(st.envelope, 0u);
            EXPECT_EQ(st.mean, 0u);
            EXPECT_EQ(st.envelope_carry, 0u);
            EXPECT_EQ(st.mean_carry, 0u);
            EXPECT_EQ(st.gain, 0);
            EXPECT_EQ(st.carry, 0u);
            EXPECT_EQ(st.applied, k_unity);
            typename catenae::stage_traits<kw>::state own;
            std::memset(&own, garbage ^ 0x5A, sizeof own);
            catenae::stage_traits<kw>::reset(stage->weighting(), own);
            EXPECT_EQ(std::memcmp(&own, &st.weighting, sizeof own), 0);
        }
    }

    // Ten seconds of zeros from rest: the mean stays 0, under every gate, so no level is taken of it,
    // and the gain applied stays unity.
    // @relation(CAT-AGC-045, CAT-AGC-050, CAT-AGC-010, scope=function)
    TYPED_TEST(agc_fixed, SilenceFromRestMovesNothing) {
        using sample = TypeParam;
        running<catenae::agc<sample, 2>> r(*catenae::agc<sample, 2>::from_spec(short_times()));
        std::vector<word<sample>>        x(2 * 4800, word<sample>{0});
        for (int k = 0; k < 100; ++k) {
            r.run_all(x, 4800);
        }
        EXPECT_EQ(r.st.mean, 0u);
        EXPECT_EQ(r.st.envelope, 0u);
        EXPECT_EQ(r.st.gain, 0);
        EXPECT_EQ(r.st.applied, k_unity);
        EXPECT_TRUE(std::all_of(x.begin(), x.end(), [](word<sample> v) { return v == word<sample>{0}; }));
    }

    // At the gate's edge, in its own units: a power exactly at the gate moves the gain, a unit under
    // it does not. One channel of Q4.27 weighed 1 has the power floor(x^2 / 4) units.
    // @relation(CAT-AGC-045, CAT-AGC-DESIGN-004, scope=function)
    TEST(agc_fixed, TheGainMovesAtTheGateAndNotAUnitUnderIt) {
        using stage_t   = catenae::agc<q4_27, 1>;
        const auto made = stage_t::from_spec(instant_means(0.0, 0.0));
        ASSERT_TRUE(made.has_value());
        const i32 x = 2000; // 10^6 units
        for (const u64 gate : {u64{999999}, u64{1000000}, u64{1000001}}) {
            auto n = made->design().numbers();
            n.gate = gate;
            running<stage_t> r(stage_t{stage_t::design_type::from_table(n)});
            i32              v = x;
            r.run(&v, &v, 1);
            EXPECT_EQ(r.st.mean, 1000000u);
            EXPECT_EQ(r.st.gain != 0, gate <= 1000000u) << gate;
        }
        // A design's own numbers are a table of the same bits.
        const auto again = stage_t::design_type::from_table(made->design().numbers());
        EXPECT_EQ(std::memcmp(&again, &made->design(), sizeof again), 0);
    }

    // A gain of 0 dB keeps the input's bits; and under the gate the gain and its carry keep theirs.
    // @relation(CAT-AGC-010, CAT-AGC-008, scope=function)
    TYPED_TEST(agc_fixed, AtUnityTheOutputIsTheInputBitForBit) {
        using sample                       = TypeParam;
        const std::vector<word<sample>>  x = words<sample>(bursts(2, {-20.0, -0.1, -60.0}, 2000, 100, 3));
        running<catenae::agc<sample, 2>> r(
            *catenae::agc<sample, 2>::from_spec(short_times().with_max_gain_db(0.0).with_min_gain_db(0.0)));
        std::vector<word<sample>> y(x.size());
        r.run(x.data(), y.data(), x.size() / 2);
        EXPECT_TRUE(catenae_test::bit_equal(x, y));
        EXPECT_EQ(r.st.applied, k_unity);
    }

    /// The state settled under a constant power: the frames until it is, at most `limit`.
    template <typename S>
    void settles_exactly(const agc_spec& spec, double level_db, std::size_t frames) {
        using stage_t = catenae::agc<S, 1>;
        running<stage_t> r(*stage_t::from_spec(spec));
        model<1>         md{r.stage.design().numbers()};
        // A square wave: a constant power.
        std::vector<word<S>> x(4800);
        for (std::size_t f = 0; f < x.size(); ++f) {
            x[f] = raw<S>((f & 1u) != 0 ? amp(level_db) : -amp(level_db));
        }
        std::vector<word<S>> y(x.size());
        for (std::size_t at = 0; at < frames; at += x.size()) {
            r.run(x.data(), y.data(), x.size());
        }
        const i32 c = copy_of<S>(x[1]);
        const u64 p = md.power(&c);
        EXPECT_EQ(r.st.envelope, p) << name_of<S>();
        EXPECT_EQ(r.st.mean, p) << name_of<S>();
        EXPECT_EQ(r.st.gain, md.asked(p)) << name_of<S>();
        const auto before = r.st;
        for (int k = 0; k < 20; ++k) {
            r.run(x.data(), y.data(), x.size());
        }
        EXPECT_EQ(std::memcmp(&before, &r.st, sizeof before), 0) << name_of<S>();
        std::printf("[ measured ] agc %s settled at %.1f dB: the means the power, the gain %+.6f dB, exactly the gain "
                    "asked for\n",
                    name_of<S>(), level_db, gain_db(r.st.gain));
    }

    // @relation(CAT-AGC-051, scope=function)
    TYPED_TEST(agc_fixed, SettledTheValuesAreExact) {
        using sample = TypeParam;
        settles_exactly<sample>(short_times(), -26.0, 60 * 1920);
        settles_exactly<sample>(short_times(), -45.0, 60 * 1920); // asks for more than the most gain
#ifndef CATENAE_TEST_EMULATED
        settles_exactly<sample>(example::microphone_spec, -26.0, 60 * 150000);
#endif
    }

    /// From rest toward a constant power whose gain asked for is `to`, from a gain of `from`: the
    /// distance covered after each frame against 1 - exp(-N / tau_q), at worst over 3 times.
    template <typename S>
    double gain_times_missed(double attack, double release, double level_db, i32 from) {
        using stage_t = catenae::agc<S, 1>;
        running<stage_t> r(*stage_t::from_spec(instant_means(attack, release)));
        model<1>         md{r.stage.design().numbers()};
        r.st.gain             = from;
        r.st.applied          = catenae::exp2_q4_27(from);
        word<S>      v        = raw<S>(amp(level_db));
        const i32    c        = copy_of<S>(v);
        const i32    d        = md.asked(md.power(&c));
        const bool   falls    = d < from;
        const double tau      = tau_q(falls ? md.n.attack_coefficient : md.n.release_coefficient);
        const double distance = static_cast<double>(d) - static_cast<double>(from);
        double       worst    = 0.0;
        const auto   frames   = static_cast<std::size_t>(3.0 * (falls ? attack : release));
        for (std::size_t n = 1; n <= frames; ++n) {
            v = raw<S>((n & 1u) != 0 ? amp(level_db) : -amp(level_db));
            r.run(&v, &v, 1);
            const double covered = (static_cast<double>(r.st.gain) - static_cast<double>(from)) / distance;
            const double off     = std::fabs(covered - (1.0 - std::exp(-static_cast<double>(n) / tau)));
            // Within 1e-6 of the distance or one unit of Q7.24, whichever is more.
            worst = std::max(worst, off / std::max(1e-6, 1.0 / std::fabs(distance)));
        }
        return worst;
    }

    // @relation(CAT-AGC-015, CAT-AGC-047, scope=function)
    TYPED_TEST(agc_fixed, TheTimesOfTheGain) {
        using sample = TypeParam;
        // Rising toward +12 dB and falling toward -12 dB from +12, at the equations' times and the
        // microphone's attack; the level at -32 dB asks +12, at -8 dB asks -12.
        const i32 twelve = catenae::narrow<i32>(std::lround(12.0 / k_bit_db * k_one));
        EXPECT_LE((gain_times_missed<sample>(192.0, 1920.0, -32.0, 0)), 1.0) << name_of<sample>();
        EXPECT_LE((gain_times_missed<sample>(192.0, 1920.0, -8.0, twelve)), 1.0) << name_of<sample>();
        EXPECT_LE((gain_times_missed<sample>(12000.0, 1920.0, -8.0, twelve)), 1.0) << name_of<sample>();
        // With a time of 0 the gain is the gain asked for after one frame.
        using stage_t = catenae::agc<sample, 1>;
        running<stage_t> r(*stage_t::from_spec(instant_means(0.0, 0.0)));
        model<1>         md{r.stage.design().numbers()};
        word<sample>     v = raw<sample>(amp(-35.0));
        const i32        c = copy_of<sample>(v);
        r.run(&v, &v, 1);
        EXPECT_EQ(r.st.gain, md.asked(md.power(&c)));
    }

    // A carried gain arrives at the gain asked for, rising and falling, exactly.
    // @relation(CAT-AGC-047, CAT-AGC-015, scope=function)
    TYPED_TEST(agc_fixed, TheGainArrives) {
        using sample = TypeParam;
#ifdef CATENAE_TEST_EMULATED
        const double times[] = {1920.0};
#else
        const double times[] = {1920.0, 12000.0, 48000.0};
#endif
        const i32 twelve = catenae::narrow<i32>(std::lround(12.0 / k_bit_db * k_one));
        for (const double tau : times) {
            for (const bool rising : {true, false}) {
                using stage_t = catenae::agc<sample, 1>;
                running<stage_t> r(*stage_t::from_spec(instant_means(tau, tau)));
                model<1>         md{r.stage.design().numbers()};
                const double     level = rising ? -32.0 : -8.0;
                r.st.gain              = rising ? 0 : twelve;
                word<sample> v         = raw<sample>(amp(level));
                const i32    c         = copy_of<sample>(v);
                const i32    d         = md.asked(md.power(&c));
                std::size_t  n         = 0;
                for (; n < static_cast<std::size_t>(30.0 * tau) && r.st.gain != d; ++n) {
                    v = raw<sample>((n & 1u) != 0 ? -amp(level) : amp(level));
                    r.run(&v, &v, 1);
                }
                EXPECT_EQ(r.st.gain, d) << name_of<sample>() << " " << tau << (rising ? " rising" : " falling");
                std::printf("[ measured ] agc %s, %s at a time of %.0f frames: the gain asked for after %.2f of it\n",
                            name_of<sample>(), rising ? "rising" : "falling", tau, static_cast<double>(n) / tau);
            }
        }
    }

    // @relation(CAT-AGC-052, scope=function)
    TYPED_TEST(agc_fixed, TheTimesOfTheMeans) {
        using sample = TypeParam;
        for (const double tau : {96.0, 2400.0}) {
            using stage_t = catenae::agc<sample, 1>;
            running<stage_t> r(
                *stage_t::from_spec(short_times().with_integration_frames(tau).with_gate_frames(tau / 4.0)));
            model<1>     md{r.stage.design().numbers()};
            const double tm      = tau_q(md.n.mean_coefficient);
            const double tg      = tau_q(md.n.gate_coefficient);
            double       worst_m = 0.0;
            double       worst_q = 0.0;
            for (std::size_t n = 1; n <= static_cast<std::size_t>(3.0 * tau); ++n) {
                word<sample> v = raw<sample>((n & 1u) != 0 ? amp(-20.0) : -amp(-20.0));
                const i32    c = copy_of<sample>(v);
                const auto   p = static_cast<double>(md.power(&c));
                r.run(&v, &v, 1);
                worst_m = std::max(
                    worst_m, std::fabs(static_cast<double>(r.st.mean) - p * -std::expm1(-static_cast<double>(n) / tm)));
                worst_q = std::max(worst_q, std::fabs(static_cast<double>(r.st.envelope)
                                                      - p * -std::expm1(-static_cast<double>(n) / tg)));
            }
            EXPECT_LE(worst_m, 1.0) << name_of<sample>() << " " << tau;
            EXPECT_LE(worst_q, 1.0) << name_of<sample>() << " " << tau;
            std::printf("[ measured ] agc %s, integration %.0f: the mean within %.3f units of P (1 - exp(-N / tau_q)), "
                        "the envelope %.3f\n",
                        name_of<sample>(), tau, worst_m, worst_q);
        }
    }

    // @relation(CAT-AGC-017, scope=function)
    TYPED_TEST(agc_fixed, TheRateOfRise) {
        using sample = TypeParam;
        // From the least gain toward the most, the means instant, over 48000 frames at a release of
        // 150000: the rise is under the bound of tau_q, within 1e-5 dB.
        using stage_t = catenae::agc<sample, 1>;
        running<stage_t> r(*stage_t::from_spec(instant_means(12000.0, 150000.0)));
        const auto&      n = r.stage.design().numbers();
        r.st.gain          = n.min_gain;
        r.st.applied       = catenae::exp2_q4_27(n.min_gain);
        std::vector<word<sample>> x(48000);
        for (std::size_t f = 0; f < x.size(); ++f) {
            x[f] = raw<sample>((f & 1u) != 0 ? amp(-49.0) : -amp(-49.0)); // asks for +29 dB, held at +24
        }
        r.run_all(x, 4800);
        const double rise = gain_db(r.st.gain) - gain_db(n.min_gain);
        const double bound =
            (gain_db(n.max_gain) - gain_db(n.min_gain)) * -std::expm1(-48000.0 / tau_q(n.release_coefficient));
        EXPECT_LE(rise, bound + 1e-5) << name_of<sample>();
        EXPECT_GT(rise, bound - 1e-3) << name_of<sample>();
    }

    /// After a passage of noise, silence: the frames on which the gain moves, and the frames until
    /// each mean is exactly 0, against their bounds.
    template <typename S>
    void stops(double gate_time, double integration, u64 gate_units, std::uint32_t seed) {
        using stage_t = catenae::agc<S, 1>;
        auto n        = stage_t::design_type::from_spec(
                     short_times().with_gate_frames(gate_time).with_integration_frames(integration))
                     ->numbers();
        n.gate = gate_units;
        running<stage_t>     r(stage_t{stage_t::design_type::from_table(n)});
        noise                s(seed);
        std::vector<word<S>> x(static_cast<std::size_t>(20.0 * integration));
        for (word<S>& v : x) {
            v = raw<S>(amp(-20.0) * s.white());
        }
        r.run_all(x, 4800);
        ASSERT_GE(r.st.envelope, gate_units);
        const double q           = static_cast<double>(r.st.envelope);
        const double vm          = static_cast<double>(r.st.mean);
        const double tg          = tau_q(n.gate_coefficient);
        const double tm          = tau_q(n.mean_coefficient);
        const double g           = static_cast<double>(gate_units);
        const double moves_bound = gate_units >= 2u ? tg * std::log(q / (g - 1.0)) : tg * (std::log(q) + 1.0) + 3.0;
        std::size_t  moved       = 0;
        std::size_t  q_zero      = 0;
        std::size_t  m_zero      = 0;
        word<S>      v           = 0;
        const auto   limit       = static_cast<std::size_t>(tm * (std::log(vm) + 1.0) + 10.0);
        for (std::size_t f = 1; f <= limit && (q_zero == 0 || m_zero == 0); ++f) {
            const i32 before = r.st.gain;
            const u32 carry  = r.st.carry;
            v                = 0;
            r.run(&v, &v, 1);
            ASSERT_EQ(v, word<S>{0});
            if (r.st.gain != before || r.st.carry != carry) {
                moved = f;
            }
            // The means are 0; what their carries hold stays, and adds nothing while they are.
            if (q_zero == 0 && r.st.envelope == 0u) {
                q_zero = f;
            }
            if (m_zero == 0 && r.st.mean == 0u) {
                m_zero = f;
            }
        }
        EXPECT_LE(static_cast<double>(moved), moves_bound) << name_of<S>() << " gate " << gate_units;
        ASSERT_GT(q_zero, 0u);
        ASSERT_GT(m_zero, 0u);
        EXPECT_LE(static_cast<double>(q_zero), tg * (std::log(q) + 1.0) + 3.0) << name_of<S>();
        EXPECT_LE(static_cast<double>(m_zero), tm * (std::log(vm) + 1.0) + 3.0) << name_of<S>();
        std::printf(
            "[ measured ] agc %s, a gate of %llu units: the gain moved on %zu frames of silence, its bound %.0f; "
            "the envelope 0 after %zu, the mean after %zu, their bounds %.0f and %.0f\n",
            name_of<S>(), static_cast<unsigned long long>(gate_units), moved, moves_bound, q_zero, m_zero,
            tg * (std::log(q) + 1.0) + 3.0, tm * (std::log(vm) + 1.0) + 3.0);
    }

    // @relation(CAT-AGC-049, scope=function)
    TYPED_TEST(agc_fixed, WhenASignalStops) {
        using sample = TypeParam;
        // The gate at -50 dB is 45035996274 units at one channel; then gates of a few units, where the
        // carry decides the last frames.
        for (const u64 gate : {u64{45035996274u}, u64{4504u}, u64{45u}, u64{2u}, u64{1u}}) {
            stops<sample>(48.0, 960.0, gate, 7);
        }
#ifndef CATENAE_TEST_EMULATED
        for (const u64 gate : {u64{45035996274u}, u64{217u}, u64{10u}, u64{1u}}) {
            stops<sample>(480.0, 9600.0, gate, 9);
        }
#endif
    }

    // @relation(CAT-AGC-019, CAT-AGC-020, scope=function)
    TYPED_TEST(agc_fixed, ADesignSetBetweenCalls) {
        using sample  = TypeParam;
        using stage_t = catenae::agc<sample, 1>;
        running<stage_t>          r(*stage_t::from_spec(instant_means(192.0, 192.0)));
        std::vector<word<sample>> x(4000);
        for (std::size_t f = 0; f < x.size(); ++f) {
            x[f] = raw<sample>((f & 1u) != 0 ? amp(-32.0) : -amp(-32.0)); // asks for +12 dB
        }
        r.run_all(x, 1000);
        const i32 held = r.st.gain;
        EXPECT_NEAR(gain_db(held), 12.0, 0.01); // q15 rounds the level by up to 0.004 dB
        // New limits of +6 dB: the gain falls inside them by the attack, frame by frame, and does
        // not jump.
        r.stage.set_design(*stage_t::design_type::from_spec(instant_means(192.0, 192.0).with_max_gain_db(6.0)));
        word<sample> v = raw<sample>(amp(-32.0));
        r.run(&v, &v, 1);
        EXPECT_LT(r.st.gain, held);
        EXPECT_GT(gain_db(r.st.gain), 11.9);
        for (std::size_t f = 0; f < 4000; ++f) {
            v = raw<sample>((f & 1u) != 0 ? amp(-32.0) : -amp(-32.0));
            r.run(&v, &v, 1);
        }
        EXPECT_NEAR(gain_db(r.st.gain), 6.0, 1e-6);
    }

    // @relation(CAT-AGC-055, scope=function)
    TYPED_TEST(agc_fixed, BesideDouble) {
        using sample = TypeParam;
        const std::vector<word<sample>> x =
            words<sample>(bursts(2, {-70.0, -30.0, -10.0, -40.0, 0.0, -75.0, -20.0}, 3000, 1000, 10));
        std::vector<double> xd(x.size());
        std::transform(x.begin(), x.end(), xd.begin(), [](word<sample> v) { return value<sample>(v); });
        std::vector<word<sample>>        xs = x;
        running<catenae::agc<sample, 2>> f(*catenae::agc<sample, 2>::from_spec(short_times(), {1.0, 0.5}));
        running<catenae::agc<double, 2>> d(*catenae::agc<double, 2>::from_spec(short_times(), {1.0, 0.5}));
        double                           worst = 0.0;
        for (std::size_t at = 0; at < x.size() / 2; ++at) {
            f.run(xs.data() + at * 2, xs.data() + at * 2, 1);
            d.run(xd.data() + at * 2, xd.data() + at * 2, 1);
            worst = std::max(worst, std::fabs(f.gain_db() - d.gain_db()));
        }
        EXPECT_LE(worst, 1e-5);
        std::printf("[ measured ] agc %s beside double over bursts: %.3g dB at worst\n", name_of<sample>(), worst);
    }

    // @relation(CAT-AGC-057, scope=function)
    TEST(agc_fixed, WhatItHolds) {
        using plain = catenae::agc<q31, 2>;
        EXPECT_EQ(sizeof(plain), 48u);
        EXPECT_EQ(sizeof(plain::state), 40u);
        EXPECT_TRUE((std::is_same<plain::workspace, catenae::no_workspace>::value));
        using bq       = catenae::biquad<q4_27, 2, 2>;
        using weighted = catenae::agc<q31, 2, bq>;
        EXPECT_EQ(sizeof(weighted), sizeof(catenae::agc_design<q31, 2>) + sizeof(bq));
        EXPECT_GE(sizeof(weighted::state), 40u + sizeof(catenae::stage_traits<bq>::state));
        EXPECT_GE(sizeof(weighted::workspace), 64u * 2u * sizeof(i32) + sizeof(catenae::stage_traits<bq>::workspace));
        const std::size_t configuration = sizeof(weighted);
        const std::size_t state         = sizeof(weighted::state);
        const std::size_t workspace     = sizeof(weighted::workspace);
        std::printf("[ measured ] agc<q31, 2, biquad<q4_27, 2, 2>>: %u bytes of configuration, %u of state, %u of "
                    "workspace\n",
                    static_cast<unsigned>(configuration), static_cast<unsigned>(state),
                    static_cast<unsigned>(workspace));
    }

    // ---- The design ----

    // @relation(CAT-AGC-DESIGN-009, scope=function)
    TYPED_TEST(agc_fixed, ASpecWithNoMemberGivenIsMade) {
        using design    = catenae::agc_design<TypeParam, 2>;
        const auto made = design::from_spec(agc_spec{});
        const auto by_place =
            design::from_spec(agc_spec{-20.0, 24.0, -12.0, -50.0, 9600.0, 480.0, 12000.0, 150000.0, 0.0});
        ASSERT_TRUE(made.has_value());
        ASSERT_TRUE(by_place.has_value());
        const auto& n = made->numbers();
        const auto& m = by_place->numbers();
        EXPECT_EQ(n.target, m.target);
        EXPECT_EQ(n.gate, m.gate);
        EXPECT_EQ(n.max_gain, m.max_gain);
        EXPECT_EQ(n.min_gain, m.min_gain);
        EXPECT_EQ(n.mean_coefficient, m.mean_coefficient);
        EXPECT_EQ(n.gate_coefficient, m.gate_coefficient);
        EXPECT_EQ(n.attack_coefficient, m.attack_coefficient);
        EXPECT_EQ(n.release_coefficient, m.release_coefficient);
        EXPECT_EQ(n.weights, m.weights);
        EXPECT_GT(n.max_gain, 0) << "a leveler, whose gain moves";
        EXPECT_TRUE((catenae::agc<TypeParam, 2>::from_spec(agc_spec{}).has_value()));
    }

    // @relation(CAT-AGC-DESIGN-006, scope=function)
    TYPED_TEST(agc_fixed, TheNumbersAreTheSpecsRoundedOnce) {
        using sample        = TypeParam;
        const agc_spec spec = example::microphone_spec.with_reference_db(-0.691);
        const auto     d    = catenae::agc_design<sample, 2>::from_spec(spec, {1.0, 0.25});
        ASSERT_TRUE(d.has_value());
        const auto& n           = d->numbers();
        const auto  bits        = [](double db) { return static_cast<i32>(std::llround(db / k_bit_db * k_one)); };
        const auto  coefficient = [](double tau) {
            return static_cast<u32>(4294967296LL - std::llround(-std::expm1(-1.0 / tau) * 4294967296.0));
        };
        EXPECT_EQ(n.target, bits(-20.0 + 0.691));
        EXPECT_EQ(n.max_gain, bits(24.0));
        EXPECT_EQ(n.min_gain, bits(-12.0));
        EXPECT_EQ(n.gate, static_cast<u64>(std::llround(std::pow(10.0, (-50.0 + 0.691) / 10.0) * std::ldexp(1.0, 51))));
        EXPECT_EQ(n.mean_coefficient, coefficient(9600.0));
        EXPECT_EQ(n.gate_coefficient, coefficient(480.0));
        EXPECT_EQ(n.attack_coefficient, coefficient(12000.0));
        EXPECT_EQ(n.release_coefficient, coefficient(150000.0));
        EXPECT_EQ(n.weights[0], 16384u);
        EXPECT_EQ(n.weights[1], 4096u);
        // Every one 1 when none are given; a time of 0 a coefficient of 0.
        const auto plain = catenae::agc_design<sample, 3>::from_spec(spec.with_attack_frames(0.0));
        ASSERT_TRUE(plain.has_value());
        EXPECT_EQ(plain->numbers().attack_coefficient, 0u);
        for (const std::uint16_t w : plain->numbers().weights) {
            EXPECT_EQ(w, 16384u);
        }
        // A gate from 2^62 units is held there: above every power.
        const auto high = catenae::agc_design<sample, 1>::from_spec(spec.with_gate_db(31.0));
        ASSERT_TRUE(high.has_value());
        EXPECT_EQ(high->numbers().gate, u64{1} << 62u);
        // The numbers in the floating numbers' order, 48 bytes at two channels.
        EXPECT_EQ(sizeof(catenae::agc_numbers<i32, 2>), 48u);
    }

    // @relation(CAT-AGC-DESIGN-007, CAT-AGC-DESIGN-002, CAT-AGC-063, scope=function)
    TYPED_TEST(agc_fixed, WhatIsOutOfRangeInFixedPoint) {
        using sample           = TypeParam;
        using one              = catenae::agc_design<sample, 1>;
        using two              = catenae::agc_design<sample, 2>;
        using sixteen          = catenae::agc_design<sample, 16>;
        const agc_spec base    = short_times();
        const auto     refused = [](const auto& made) {
            return !made.has_value() && made.error() == catenae::status::out_of_range;
        };
        // The most gain: its word at 4 bits from 24.0823996 dB.
        EXPECT_TRUE(one::from_spec(base.with_max_gain_db(24.0823)).has_value());
        EXPECT_TRUE(refused(one::from_spec(base.with_max_gain_db(24.0824))));
        // The gate: its units round to 0 below half a unit.
        EXPECT_TRUE(one::from_spec(base.with_gate_db(-159.5)).has_value());
        EXPECT_TRUE(refused(one::from_spec(base.with_gate_db(-159.6))));
        EXPECT_TRUE(two::from_spec(base.with_gate_db(-156.5)).has_value());
        EXPECT_TRUE(refused(two::from_spec(base.with_gate_db(-156.6))));
        EXPECT_TRUE(sixteen::from_spec(base.with_gate_db(-147.45)).has_value());
        EXPECT_TRUE(refused(sixteen::from_spec(base.with_gate_db(-147.55))));
        EXPECT_EQ(one::from_spec(base.with_gate_db(-158.0))->numbers().gate, 1u); // made at one, up to 3.01 dB above it
        // Less the reference.
        EXPECT_TRUE(one::from_spec(base.with_gate_db(-159.5 - 0.691).with_reference_db(-0.691)).has_value());
        // A weight: from 4 - 2^-15 its word is 65536; above 0 and below 2^-15 it is 0.
        EXPECT_TRUE(one::from_spec(base, {3.99996}).has_value());
        EXPECT_TRUE(refused(one::from_spec(base, {3.999969482421875})));
        EXPECT_EQ(two::from_spec(base, {1.0, 3.0517578125e-05})->numbers().weights[1], 1u); // 2^-15, held as 2^-14
        EXPECT_EQ(two::from_spec(base, {1.0, 4.57763671875e-05})->numbers().weights[1], 1u);
        EXPECT_TRUE(refused(two::from_spec(base, {1.0, 3.0e-05})));
        EXPECT_TRUE(two::from_spec(base, {1.0, 0.0}).has_value());
        // A time whose step rounds to 0 in Q0.32, past 2^33 frames.
        EXPECT_EQ(one::from_spec(base.with_release_frames(8.5e9))->numbers().release_coefficient, 0xFFFFFFFFu);
        EXPECT_TRUE(refused(one::from_spec(base.with_release_frames(8.6e9))));
        EXPECT_TRUE(refused(one::from_spec(base.with_integration_frames(8.6e9))));
        // What double refuses, refused alike; and every invalid argument before any of these.
        EXPECT_TRUE(refused(one::from_spec(base.with_gate_db(-191.0))));
        EXPECT_TRUE(refused(one::from_spec(base.with_target_db(201.0))));
        EXPECT_EQ(one::from_spec(base.with_max_gain_db(30.0).with_min_gain_db(1.0)).error(),
                  catenae::status::invalid_argument);
        EXPECT_EQ(one::from_spec(base.with_max_gain_db(30.0), {-1.0}).error(), catenae::status::invalid_argument);
    }

    // @relation(CAT-AGC-DESIGN-008, scope=function)
    TEST(agc_fixed, ATableThatIsNotIsRefusedAtRunTime) {
        using design_t  = catenae::agc_design<q31, 2>;
        const auto good = design_t::from_spec(short_times())->numbers();
        EXPECT_TRUE(catenae::detail::agc_valid(good));
        auto       bad     = good;
        const auto refused = [](const catenae::agc_numbers<i32, 2>& n) {
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(design_t::from_table(n)));
        };
        bad.target = 557327053;
        refused(bad);
        bad          = good;
        bad.min_gain = 1;
        refused(bad);
        bad          = good;
        bad.min_gain = -557327053;
        refused(bad);
        bad          = good;
        bad.max_gain = -1;
        refused(bad);
        bad          = good;
        bad.max_gain = 4 * k_one;
        refused(bad);
        bad      = good;
        bad.gate = 0u;
        refused(bad);
        bad      = good;
        bad.gate = (u64{1} << 62u) + 1u;
        refused(bad);
        bad         = good;
        bad.weights = {0u, 0u};
        refused(bad);
        // Every coefficient is a step: 0 and the largest are both accepted.
        bad                     = good;
        bad.mean_coefficient    = 0u;
        bad.release_coefficient = 0xFFFFFFFFu;
        EXPECT_TRUE(catenae::detail::agc_valid(bad));
    }

    // ---- The limits ----

    // @relation(CAT-AGC-058, scope=function)
    TEST(agc_fixed, ATimeRunsAtItsStep) {
        for (const double tau : {1e5, 1e8, 1e9}) {
            double worst = 0.0;
            double bound = 0.0;
            for (int i = -500; i <= 500; ++i) {
                const double t = tau * (1.0 + 1e-3 * static_cast<double>(i) / 500.0);
                const auto   d = catenae::agc_design<q31, 1>::from_spec(short_times().with_release_frames(t));
                ASSERT_TRUE(d.has_value());
                const double x   = t / 8589934592.0;
                const double off = std::fabs(tau_q(d->numbers().release_coefficient) / t - 1.0);
                EXPECT_LE(off, x / (1.0 - x) * (1.0 + 1e-9)) << t;
                worst = std::max(worst, off);
                bound = std::max(bound, x / (1.0 - x));
            }
            std::printf("[ measured ] agc fixed point: times near %.0e frames run off their own by up to %.4f%%, the "
                        "bound %.4f%%\n",
                        tau, 100.0 * worst, 100.0 * bound);
        }
    }

    // @relation(CAT-AGC-059, scope=function)
    TEST(agc_fixed, TheGateIsRoundedToTheUnits) {
        const auto sweep = [](auto design, double from, int power_bits) {
            using design_t = decltype(design);
            double worst   = 0.0;
            double bound   = 0.0;
            for (int i = 0; i <= 1000; ++i) {
                const double db = from + 1e-3 * static_cast<double>(i);
                const auto   d  = design_t::from_spec(short_times().with_gate_db(db));
                const double u  = std::pow(10.0, db / 10.0) * std::ldexp(1.0, power_bits);
                const double b  = -10.0 * std::log10(1.0 - 1.0 / (2.0 * u));
                const double e  = std::fabs(10.0 * std::log10(static_cast<double>(d->numbers().gate) / u));
                EXPECT_LE(e, b + 1e-12) << db;
                worst = std::max(worst, e);
                bound = std::max(bound, b);
            }
            std::printf(
                "[ measured ] agc fixed point: a gate from %.0f dB, P %d: rounded by %.4f dB at worst, the bound "
                "%.4f\n",
                from, power_bits, worst, bound);
        };
        sweep(catenae::agc_design<q31, 1>::from_spec(short_times()).value(), -130.0, 52);
        sweep(catenae::agc_design<q31, 2>::from_spec(short_times()).value(), -130.0, 51);
        sweep(catenae::agc_design<q31, 1>::from_spec(short_times()).value(), -150.0, 52);
        sweep(catenae::agc_design<q31, 2>::from_spec(short_times()).value(), -150.0, 51);
        // Between half a unit and one, made at one: up to 3.01 dB above the gate asked.
        const double half = 10.0 * std::log10(0.5 / std::ldexp(1.0, 52)) + 1e-6;
        EXPECT_EQ((catenae::agc_design<q31, 1>::from_spec(short_times().with_gate_db(half))->numbers().gate), 1u);
        EXPECT_NEAR(-half - 10.0 * std::log10(std::ldexp(1.0, 52)), 3.0103, 1e-4);
    }

#ifndef CATENAE_TEST_EMULATED

    // Noise in Q4.27 whose power is a few units: the integer mean beside the same mean of the
    // unfloored powers in double, at the integer's own step.
    // @relation(CAT-AGC-060, scope=function)
    TEST(agc_fixed, NearTheLeastUnitTheLevelReadsLow) {
        const auto measure = [](auto stage_tag, double each_db, int power_bits) {
            using stage_t              = decltype(stage_tag);
            constexpr std::size_t ch   = running<stage_t>::channels;
            const auto            made = stage_t::from_spec(short_times().with_integration_frames(2400.0));
            running<stage_t>      r(*made);
            const double a = 1.0 - static_cast<double>(r.stage.design().numbers().mean_coefficient) / 4294967296.0;
            noise        s(19);
            double       md    = 0.0;
            double       under = 0.0;
            double       over  = 0.0;
            std::array<i32, ch> x{};
            for (std::size_t f = 0; f < 96000; ++f) {
                double p = 0.0;
                for (std::size_t c = 0; c < ch; ++c) {
                    x[c] = raw<q4_27>(amp(each_db) * s.white());
                    p += static_cast<double>(x[c]) * static_cast<double>(x[c]) * 16384.0;
                }
                p  = std::ldexp(p, -(68 - power_bits));
                md = md + a * (p - md);
                r.run(x.data(), x.data(), 1);
                if (f > 4800) {
                    under = std::max(under, md - static_cast<double>(r.st.mean));
                    over  = std::max(over, static_cast<double>(r.st.mean) - md);
                }
            }
            EXPECT_LE(under, 2.0) << each_db;
            EXPECT_LE(over, 1.0) << each_db;
            std::printf("[ measured ] agc Q4.27, %u channels at %.0f dB each: the mean at most %.2f units under "
                        "double's and %.2f over, of %.1f\n",
                        static_cast<unsigned>(ch), each_db, under, over, md);
        };
        measure(catenae::agc<q4_27, 1>{*catenae::agc_design<q4_27, 1>::from_spec(short_times())}, -150.0, 52);
        measure(catenae::agc<q4_27, 2>{*catenae::agc_design<q4_27, 2>::from_spec(short_times())}, -150.0, 51);
        measure(catenae::agc<q4_27, 1>{*catenae::agc_design<q4_27, 1>::from_spec(short_times())}, -140.0, 52);
    }

#endif

    // @relation(CAT-AGC-061, scope=function)
    TEST(agc_fixed, TheGainApplied) {
        const i32 most   = 4 * k_one;
        const i32 forty  = catenae::narrow<i32>(std::lround(-40.0 / k_bit_db * k_one));
        const i32 muted  = catenae::narrow<i32>(std::lround(-168.6 / k_bit_db * k_one));
        double    rel    = 0.0;
        double    units  = 0.0;
        double    coarse = 0.0;
        for (i32 g = most - 1; g > muted - 4 * k_one; g -= 997) {
            const i32    a     = catenae::exp2_q4_27(g);
            const double exact = std::ldexp(std::exp2(static_cast<double>(g) / k_one), 27);
            if (g >= forty) {
                rel = std::max(rel, std::fabs(20.0 * std::log10(static_cast<double>(a) / exact)));
            }
            else {
                units = std::max(units, std::fabs(static_cast<double>(a) - exact));
                if (g < muted) {
                    EXPECT_EQ(a, 0) << g;
                }
                if (a > 0 && gain_db(g) >= -168.0 && gain_db(g) < -167.0) {
                    coarse = std::max(coarse, 20.0 * std::log10(static_cast<double>(a) / exact));
                }
            }
        }
        EXPECT_LE(rel, 3.24e-6);
        EXPECT_LE(units, 0.51); // half a unit of rounding, and the polynomial's own error toward -40 dB
        EXPECT_LE(coarse, 5.45);
        EXPECT_NEAR(coarse, 5.44, 0.005); // the requirement's figure, reached, to its last digit
        std::printf("[ measured ] agc fixed point: the gain applied within %.3g dB of 2^g from -40 dB to the most, "
                    "%.3f units below; from -168 to -167 dB up to %.2f dB above it\n",
                    rel, units, coarse);
    }

    /// A stage held at its most gain, its means instant.
    template <typename S>
    running<catenae::agc<S, 1>> at_the_most(double most_db) {
        using stage_t = catenae::agc<S, 1>;
        running<stage_t> r(*stage_t::from_spec(instant_means(0.0, 0.0).with_max_gain_db(most_db)));
        word<S>          v = raw<S>(amp(-45.0)); // asks for +25 dB
        r.run(&v, &v, 1);
        return r;
    }

    // @relation(CAT-AGC-062, scope=function)
    TYPED_TEST(agc_fixed, TheOutputSaturatesAtTheWord) {
        using sample = TypeParam;
        // At +24 dB, a sample at a quarter of the word's reach passes it.
        auto r = at_the_most<sample>(24.0);
        ASSERT_NEAR(gain_db(r.st.gain), 24.0, 1e-6);
        const double reach = std::is_same<sample, q4_27>::value ? 16.0 : 1.0;
        // A gate no power reaches: the gain holds from now on.
        auto n = r.stage.design().numbers();
        n.gate = u64{1} << 62u;
        r.stage.set_design(catenae::agc_design<sample, 1>::from_table(n));
        for (const double v : {0.3, -0.3, 0.9, -0.9}) {
            word<sample> x = raw<sample>(v * reach);
            r.run(&x, &x, 1);
            EXPECT_EQ(x, v > 0.0 ? std::numeric_limits<word<sample>>::max() : std::numeric_limits<word<sample>>::min())
                << name_of<sample>() << " " << v;
        }
        // Under the word, the product rounded.
        word<sample> x = raw<sample>(0.01 * reach);
        r.run(&x, &x, 1);
        EXPECT_EQ(x, output_of<sample>(raw<sample>(0.01 * reach), r.st.applied));
    }

    // @relation(CAT-AGC-065, scope=function)
    TEST(agc_fixed, AQ427InputWithinFullScaleNeverReaches16) {
        auto r = at_the_most<q4_27>(24.08);
        ASSERT_GT(r.st.applied, 15 * k_unity);
        auto n = r.stage.design().numbers();
        n.gate = u64{1} << 62u;
        r.stage.set_design(catenae::agc_design<q4_27, 1>::from_table(n));
        noise s(37);
        for (int i = 0; i < 100000; ++i) {
            i32       x     = i < 2 ? (i == 0 ? k_unity : -k_unity) : raw<q4_27>(s.unit() * 2.0 - 1.0);
            const i64 exact = floor_div(static_cast<i64>(x) * r.st.applied + (i64{1} << 26u), k_unity);
            r.run(&x, &x, 1);
            ASSERT_EQ(static_cast<i64>(x), exact) << i;
            ASSERT_NE(x, std::numeric_limits<i32>::min());
        }
    }

#ifndef CATENAE_TEST_EMULATED

    constexpr double k_pi = 3.14159265358979323846;

    // @relation(CAT-AGC-064, scope=function)
    TEST(agc_fixed, AQ427InputAboveFullScaleHasNoHeadroom) {
        using kw4           = catenae::biquad<q4_27, 1, 2>;
        using kwd           = catenae::biquad<double, 1, 2>;
        const agc_spec spec = short_times().with_integration_frames(4800.0).with_max_gain_db(0.0).with_min_gain_db(0.0);
        const double   pins[][2] = {{10.0, 0.0}, {11.0, -0.27}, {14.0, -1.57}, {15.99, -2.46}};
        for (const auto& pin : pins) {
            running<catenae::agc<q4_27, 1, kw4>>  f(*catenae::agc<q4_27, 1, kw4>::from_spec(
                spec, kw4{*catenae::k_weighting_design<q4_27>::from_spec(catenae::loudness_spec{48000.0})}));
            running<catenae::agc<double, 1, kwd>> d(*catenae::agc<double, 1, kwd>::from_spec(
                spec, kwd{*catenae::k_weighting_design<double>::from_spec(catenae::loudness_spec{48000.0})}));
            std::vector<i32>                      x(48000);
            std::vector<double>                   xd(x.size());
            for (std::size_t i = 0; i < x.size(); ++i) {
                x[i]  = raw<q4_27>(pin[0] * std::sin(2.0 * k_pi * 10000.0 * static_cast<double>(i) / 48000.0));
                xd[i] = value<q4_27>(x[i]);
            }
            f.run_all(x, 4800);
            d.run_all(xd, 4800);
            const double off = 10.0 * std::log10(std::ldexp(static_cast<double>(f.st.mean), -52) / d.st.mean);
            if (pin[0] < 10.5) {
                EXPECT_LE(std::fabs(off), 0.001);
            }
            else {
                EXPECT_NEAR(off, pin[1], 0.02);
            }
            std::printf("[ measured ] agc Q4.27, K-weighted: a 10 kHz sine at %.2f full scales reads %+.3f dB against "
                        "double\n",
                        pin[0], off);
        }
    }

    // @relation(CAT-AGC-056, scope=function)
    TEST(agc_fixed, ASteadyProgrammeAtItsTargetInQ427) {
        using kw         = catenae::biquad<q4_27, 2, 2>;
        using meter_t    = catenae::loudness_meter<double, 2, 960, 5>;
        const auto meter = meter_t::from_spec(catenae::loudness_spec{48000.0});
        ASSERT_TRUE(meter.has_value());
        running<catenae::agc<q4_27, 2, kw>> r(
            *catenae::agc<q4_27, 2, kw>::from_spec(example::programme_spec, k_weighting<2>()));
        auto                st = std::make_unique<typename meter_t::state>(typename meter_t::state{});
        std::vector<i32>    x(2 * 4800);
        std::vector<double> y(x.size());
        for (std::size_t at = 0; at < std::size_t{30} * 48000; at += 4800) {
            for (std::size_t i = 0; i < 4800; ++i) {
                const i32 v =
                    raw<q4_27>(amp(-33.0) * std::sin(2.0 * k_pi * 997.0 * static_cast<double>(at + i) / 48000.0));
                x[i * 2]     = v;
                x[i * 2 + 1] = v;
            }
            r.run(x.data(), x.data(), 4800);
            std::transform(x.begin(), x.end(), y.begin(), [](i32 v) { return value<q4_27>(v); });
            meter->analyze(*st, catenae::span<const double>(y.data(), y.size()));
        }
        const double out = meter_t::lufs(meter->result(*st).momentary);
        EXPECT_NEAR(out, -23.0, 0.05);
        std::printf("[ measured ] agc Q4.27, K-weighted: a tone 10 dB under -23 LUFS reads %.3f LUFS after 30 s\n",
                    out);
    }

#endif

} // namespace
