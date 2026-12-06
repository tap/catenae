/// @file test_iir_thirdband_saturation.cpp
/// @brief The recursive third-band in each fixed format (include/catenae/iir_thirdband.h): the
/// exact mean of three, full-scale DC, the joints' headroom under full-scale drives and under each
/// joint's own worst one, the output's saturation, and the frames to an exactly zero state.
//
// Copyright 2026 Timothy Place
//
// The drives and their bounds are the half-band's (tests/test_iir_saturation.cpp), at three guard
// bits; the worst case of each joint and the mean's check are this stage's own.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/detail/iir_allpass.h"
#include "catenae/iir_thirdband.h"
#include "catenae/profile.h"
#include "test_iir_measure.h"

namespace {

    namespace m = catenae_test::iir_measure;

#if defined(CATENAE_TEST_EMULATED)
    constexpr std::size_t   k_drive_frames = 400;   // under an emulator: shorter drives,
    constexpr std::size_t   k_drive_stride = 5;     // the first, sixth and eleventh of them,
    constexpr std::uint32_t k_triples      = 20000; // fewer triples a kind,
    constexpr bool          k_every_design = false; // and each joint's worst case at divisor 1 alone
#else
    constexpr std::size_t   k_drive_frames = 1200;
    constexpr std::size_t   k_drive_stride = 1;
    constexpr std::uint32_t k_triples      = 1000000;
    constexpr bool          k_every_design = true;
#endif

    template <typename S>
    class iir_thirdband_saturation : public ::testing::Test {};

    using fixed_formats = ::testing::Types<catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(iir_thirdband_saturation, fixed_formats, );

    template <typename S>
    constexpr const char* k_format =
        std::is_same<S, catenae::q15>::value ? "Q15" : (std::is_same<S, catenae::q31>::value ? "Q31" : "Q4.27");

    /// One unit of the stage's joints: Q3.28 behind int16_t, Q3.59 behind int32_t.
    template <typename V>
    constexpr double k_joint_unit = sizeof(V) == 2 ? 268435456.0 : 576460752303423488.0;

    using catenae::iir_phase;

    template <iir_phase Phase>
    constexpr const char* k_phase = Phase == iir_phase::nonlinear ? "nonlinear" : "near-linear";

    /// One direction of a third-band in a variant, in S and in double beside it.
    template <typename S, std::uint32_t Up, typename Profile, std::uint32_t Divisor, iir_phase Phase>
    struct shape {
        using ratio                         = catenae::ratio_t<Up, Up == 3 ? 1 : 3>;
        using stage                         = catenae::iir_thirdband<S, 1, ratio, Profile, Divisor, Phase>;
        using oracle                        = catenae::iir_thirdband<double, 1, ratio, Profile, Divisor, Phase>;
        static constexpr bool        is_up  = Up == 3;
        static constexpr std::size_t period = Up == 3 ? 1 : 3; ///< input frames a path frame
    };

    /// fn(shape) for both directions.
    template <typename S, typename Profile, std::uint32_t Divisor, iir_phase Phase, typename Fn>
    void for_each_shape(Fn&& fn) {
        fn(shape<S, 1, Profile, Divisor, Phase>{});
        fn(shape<S, 3, Profile, Divisor, Phase>{});
    }

    /// The headroom drives: the half-band's square waves and clipped sines.
    template <typename V>
    std::vector<std::vector<V>> drives() {
        const std::vector<std::vector<V>> all = m::full_scale_drives<V>(k_drive_frames, {0.011, 0.13, 0.23, 0.37});
        std::vector<std::vector<V>>       kept;
        for (std::size_t i = 0; i < all.size(); i += k_drive_stride) {
            kept.push_back(all[i]);
        }
        return kept;
    }

    template <typename Array>
    bool all_zero(const Array& a) {
        return std::all_of(a.begin(), a.end(), [](auto v) { return v == 0; });
    }

    // ---- The mean of three ---------------------------------------------------------------------

    /// high 2^32 + low: wide enough for three state words' sum.
    struct wide {
        std::int64_t  high;
        std::uint32_t low;
    };

    wide widened(std::int64_t v) {
        const std::int64_t two32 = std::int64_t{1} << 32;
        std::int64_t       high  = v / two32;
        std::int64_t       low   = v % two32;
        if (low < 0) {
            low += two32;
            high -= 1;
        }
        return {high, static_cast<std::uint32_t>(low)};
    }

    wide operator+(wide x, wide y) {
        const std::uint64_t low = std::uint64_t{x.low} + y.low;
        return {x.high + y.high + static_cast<std::int64_t>(low >> 32u), static_cast<std::uint32_t>(low)};
    }

    bool operator<(wide x, wide y) {
        return x.high != y.high ? x.high < y.high : x.low < y.low;
    }

    /// Whether `got` is the three words' sum over `divisor` (3 2^k), rounded half up and saturated
    /// to [lo, hi], judged by the definition and by nothing the library computes: q is the rounded
    /// quotient exactly when q divisor - divisor / 2 <= sum < q divisor + divisor / 2.
    bool is_the_mean(std::int64_t a, std::int64_t b, std::int64_t c, std::int64_t divisor, std::int64_t lo,
                     std::int64_t hi, std::int64_t got) {
        const wide         sum   = widened(a) + widened(b) + widened(c);
        const std::int64_t half  = divisor / 2;
        const wide         floor = widened(got * divisor - half); // |got| <= 2^31 and divisor < 2^32
        const wide         ceil  = widened(got * divisor + half);
        if (got < lo || got > hi) {
            return false;
        }
        const bool at_least = got == lo || !(sum < floor);
        const bool below    = got == hi || sum < ceil;
        return at_least && below;
    }

    struct counter {
        std::uint32_t state;

        std::uint64_t next() {
            std::uint64_t word = 0;
            for (int half = 0; half < 2; ++half) {
                state ^= state << 13;
                state ^= state >> 17;
                state ^= state << 5;
                word = (word << 32u) | state;
            }
            return word;
        }
    };

    /// Three words of State by `kind`: whole words; words inside `inside` bits; two that nearly
    /// cancel beside a small one; and sums within 2 of a tie or of the tie beside a rail (the mean
    /// an integer and a half).
    template <typename State>
    void triple(counter& rng, int kind, int inside, std::int64_t divisor, std::int64_t lo, std::int64_t hi, State* j) {
        constexpr int bits = static_cast<int>(8 * sizeof(State));
        const auto    word = [&rng](int width) {
            const std::uint64_t r = rng.next();
            if (width >= 64) {
                return catenae::detail::twos_complement<std::int64_t>(r);
            }
            return static_cast<std::int64_t>(r >> static_cast<unsigned>(64 - width))
                   - (std::int64_t{1} << static_cast<unsigned>(width - 1));
        };
        if (kind == 0) {
            for (int i = 0; i < 3; ++i) {
                j[i] = static_cast<State>(word(bits));
            }
        }
        else if (kind == 1) {
            for (int i = 0; i < 3; ++i) {
                j[i] = static_cast<State>(word(inside));
            }
        }
        else if (kind == 2) {
            j[0] = static_cast<State>(word(bits - 1));
            j[1] = static_cast<State>(-static_cast<std::int64_t>(j[0]) + word(12));
            j[2] = static_cast<State>(word(20));
        }
        else {
            // The quotient q, then a sum q divisor - divisor / 2 + t for t in -2 to 2, split into
            // three words that each fit: two random ones well inside, the third what is left.
            const std::int64_t span   = hi - lo;
            const std::int64_t q      = kind == 3
                                            ? lo + static_cast<std::int64_t>(rng.next() % static_cast<std::uint64_t>(span))
                                            : (kind == 4 ? hi + static_cast<std::int64_t>(rng.next() % 3u)
                                                         : lo - static_cast<std::int64_t>(rng.next() % 3u) + 1);
            const std::int64_t target = q * divisor - divisor / 2 + static_cast<std::int64_t>(rng.next() % 5u) - 2;
            const std::int64_t third  = target / 3;
            const std::int64_t spread = word(inside - 4);
            j[0]                      = static_cast<State>(third + spread);
            j[1]                      = static_cast<State>(third - spread + word(10));
            j[2] = static_cast<State>(target - static_cast<std::int64_t>(j[0]) - static_cast<std::int64_t>(j[1]));
        }
    }

    /// Every kind of triple through the arithmetic's mean of three at `Guard` bits.
    template <typename V, int Guard>
    std::uint32_t every_mean_is_exact() {
        using arith                    = catenae::detail::allpass_arithmetic<V, Guard>;
        using state                    = typename arith::state;
        constexpr int          bits    = static_cast<int>(8 * sizeof(state));
        constexpr std::int64_t divisor = 3 * (std::int64_t{1} << static_cast<unsigned>(arith::k_shift));
        constexpr std::int64_t lo      = std::numeric_limits<V>::min();
        constexpr std::int64_t hi      = std::numeric_limits<V>::max();
        counter       rng{0x3c6ef372u + static_cast<std::uint32_t>(Guard) + static_cast<std::uint32_t>(sizeof(V))};
        std::uint32_t wrong = 0;
        for (int kind = 0; kind < 6; ++kind) {
            for (std::uint32_t i = 0; i < k_triples; ++i) {
                state j[3] = {};
                triple<state>(rng, kind, bits - 1, divisor, lo, hi, j);
                const std::int64_t got = arith::output_mean3(j[0], j[1], j[2]);
                wrong += is_the_mean(j[0], j[1], j[2], divisor, lo, hi, got) ? 0u : 1u;
            }
        }
        // The extremes: every corner of the word.
        const state ends[3] = {std::numeric_limits<state>::min(), state{0}, std::numeric_limits<state>::max()};
        for (const state a : ends) {
            for (const state b : ends) {
                for (const state c : ends) {
                    const std::int64_t got = arith::output_mean3(a, b, c);
                    wrong += is_the_mean(a, b, c, divisor, lo, hi, got) ? 0u : 1u;
                }
            }
        }
        return wrong;
    }

    // The check is the definition's own inequality, in sums split at bit 32, so it shares neither
    // the shift nor the reciprocal with what it checks. Three guard bits are the stage's; two are
    // the arithmetic's other count, which no stage runs the mean at.
    // @relation(CAT-IIR-THIRDBAND-009, scope=function)
    TEST(iir_thirdband_mean, TheMeanOfThreeIsExactRoundHalfUpAndSaturating) {
        EXPECT_EQ((every_mean_is_exact<std::int16_t, 3>()), 0u) << "Q15 on Q3.28";
        EXPECT_EQ((every_mean_is_exact<std::int32_t, 3>()), 0u) << "Q31 on Q3.59";
        EXPECT_EQ((every_mean_is_exact<std::int16_t, 2>()), 0u) << "Q15 on Q2.29";
        EXPECT_EQ((every_mean_is_exact<std::int32_t, 2>()), 0u) << "Q31 on Q2.60";
        // The check itself: it refuses a neighbour of the right answer, and a tie rounds up.
        const std::int64_t d = 3 * 8192;
        EXPECT_TRUE(is_the_mean(d, d, d, d, -32768, 32767, 3));
        EXPECT_FALSE(is_the_mean(d, d, d, d, -32768, 32767, 2));
        EXPECT_FALSE(is_the_mean(d, d, d, d, -32768, 32767, 4));
        EXPECT_TRUE(is_the_mean(d / 2, 0, 0, d, -32768, 32767, 1)) << "a tie rounds up";
        EXPECT_TRUE(is_the_mean(-d / 2, 0, 0, d, -32768, 32767, 0)) << "a tie rounds up, below zero too";
        EXPECT_TRUE(is_the_mean(-d / 2 - 1, 0, 0, d, -32768, 32767, -1));
        using q15                  = catenae::detail::allpass_arithmetic<std::int16_t, 3>;
        constexpr std::int32_t tie = 3 * 4096; // half of 3 2^13
        static_assert(q15::output_mean3(tie, 0, 0) == 1 && q15::output_mean3(-tie, 0, 0) == 0
                          && q15::output_mean3(-tie - 1, 0, 0) == -1,
                      "ties round up, in a constant expression");
        static_assert(
            q15::output_mean3(std::numeric_limits<std::int32_t>::max(), std::numeric_limits<std::int32_t>::max(),
                              std::numeric_limits<std::int32_t>::max())
                    == 32767
                && q15::output_mean3(std::numeric_limits<std::int32_t>::min(), std::numeric_limits<std::int32_t>::min(),
                                     std::numeric_limits<std::int32_t>::min())
                       == -32768,
            "the rails");
    }

    // ---- Full-scale DC -------------------------------------------------------------------------

    /// Full-scale DC of either sign, and a small level, through both directions: the allpass
    /// sections pass DC at gain 1, the mean of three is exact, and the truncations leave at most
    /// 1 LSB. A step is settled when the stage's tail has passed, the time a joint's full range
    /// takes to decay: the 96 input frames after it are judged.
    template <typename S, typename Profile, std::uint32_t Divisor, iir_phase Phase>
    void dc_settles_at_its_level(long long& worst) {
        using v = catenae::storage_t<S>;
        for_each_shape<S, Profile, Divisor, Phase>([&worst](auto sh) {
            using stage_t                 = typename decltype(sh)::stage;
            using chain_t                 = catenae::chain<stage_t>;
            constexpr std::size_t judged  = 96;
            constexpr std::size_t settled = 3 * ((stage_t::tail_frames() + 2) / 3);
            for (const v level : {std::numeric_limits<v>::max(), std::numeric_limits<v>::min(), v{12345}}) {
                m::instance<chain_t> c;
                static_cast<void>(c.run(std::vector<v>(settled, level)));
                const std::vector<v> y = c.run(std::vector<v>(judged, level));
                ASSERT_EQ(y.size(), decltype(sh)::is_up ? 3 * judged : judged / 3);
                for (std::size_t i = 0; i < y.size(); ++i) {
                    const long long off = std::llabs(static_cast<long long>(y[i]) - static_cast<long long>(level));
                    ASSERT_LE(off, 1) << "level " << static_cast<long long>(level) << " at " << i << " past the tail";
                    worst = std::max(worst, off);
                }
            }
        });
    }

    template <typename S, iir_phase Phase>
    void dc_settles_at_every_profile() {
        long long worst = 0;
        dc_settles_at_its_level<S, catenae::super_economy, 1, Phase>(worst);
        dc_settles_at_its_level<S, catenae::economy, 1, Phase>(worst);
        dc_settles_at_its_level<S, catenae::balanced, 1, Phase>(worst);
        dc_settles_at_its_level<S, catenae::transparent, 1, Phase>(worst);
        dc_settles_at_its_level<S, catenae::economy, 4, Phase>(worst);
        dc_settles_at_its_level<S, catenae::transparent, 8, Phase>(worst);
        std::printf("[ measured ] %s %s: DC at either rail and at a small level settles within %d LSB of itself\n",
                    k_phase<Phase>, k_format<S>, static_cast<int>(worst));
    }

    // @relation(CAT-IIR-THIRDBAND-008, scope=function)
    TYPED_TEST(iir_thirdband_saturation, FullScaleDcSettlesWithinOneLsb) {
        dc_settles_at_every_profile<TypeParam, iir_phase::nonlinear>();
    }

    // @relation(CAT-IIR-THIRDBAND-008, scope=function)
    TYPED_TEST(iir_thirdband_saturation, NearLinearFullScaleDcSettlesWithinOneLsb) {
        dc_settles_at_every_profile<TypeParam, iir_phase::near_linear>();
    }

    // ---- The headroom --------------------------------------------------------------------------

    struct headroom {
        double      largest = 0.0; ///< the largest joint, in full scales
        std::size_t clipped = 0;   ///< outputs the double stage puts past full scale
    };

    /// Every joint stays inside its three guard bits (below 8 full scales) and every output within
    /// 2 LSB (Q15) or 1e-8 (Q31) of the double stage clamped to the format, so nothing wrapped; past
    /// full scale the output is the rail, its sign the reference's.
    template <typename S, typename Profile, iir_phase Phase>
    void drive_never_wraps(headroom& seen) {
        using v = catenae::storage_t<S>;
        for_each_shape<S, Profile, 1, Phase>([&seen](auto sh) {
            using chain_t  = catenae::chain<typename decltype(sh)::stage>;
            using oracle_t = catenae::chain<typename decltype(sh)::oracle>;
            for (const std::vector<v>& x : drives<v>()) {
                m::instance<chain_t>  c;
                m::instance<oracle_t> ref;
                std::vector<double>   xd(x.size());
                for (std::size_t i = 0; i < x.size(); ++i) {
                    xd[i] = m::to_unit(x[i]);
                }
                std::vector<v> y(c.outputs_for(x.size()));
                double         peak = 0.0;
                std::size_t    made = 0;
                for (std::size_t i = 0; i < x.size(); i += 9) {
                    made += c.process(x.data() + i, std::min<std::size_t>(9, x.size() - i), y.data() + made);
                    peak = std::max(peak, m::peak_of(chain_t::template stage_state<0>(c.state()).joints));
                }
                ASSERT_EQ(made, y.size());
                const std::vector<double> yd = ref.run(xd);
                ASSERT_EQ(yd.size(), y.size());
                seen.largest = std::max(seen.largest, peak / k_joint_unit<v>);
                ASSERT_LT(peak / k_joint_unit<v>, 8.0) << "three guard bits";
                const double lsb   = 1.0 / m::full_scale<v>;
                const double bound = sizeof(v) == 2 ? 2.0 * lsb : 1e-8;
                for (std::size_t i = 0; i < y.size(); ++i) {
                    const double clamped = std::min(1.0 - lsb, std::max(-1.0, yd[i]));
                    ASSERT_LE(std::fabs(m::to_unit(y[i]) - clamped), bound) << "output " << i;
                    if (std::fabs(yd[i]) > 1.0) {
                        ASSERT_EQ(y[i], m::rail<v>(yd[i])) << "saturated, never wrapped, at " << i;
                        ++seen.clipped;
                    }
                }
            }
        });
    }

    template <typename S, iir_phase Phase>
    void drives_never_wrap() {
        headroom seen;
        drive_never_wraps<S, catenae::super_economy, Phase>(seen);
        drive_never_wraps<S, catenae::economy, Phase>(seen);
        drive_never_wraps<S, catenae::balanced, Phase>(seen);
        drive_never_wraps<S, catenae::transparent, Phase>(seen);
        const unsigned clipped = m::printable(seen.clipped);
        std::printf("[ measured ] %s %s: the largest joint under full-scale drive is %.3f of full scale (limit 8); "
                    "%u outputs past full scale, every one at the rail\n",
                    k_phase<Phase>, k_format<S>, seen.largest, clipped);
        EXPECT_GT(seen.clipped, 0u) << "the drives reach the output's saturation";
    }

    // @relation(CAT-IIR-THIRDBAND-008, scope=function)
    TYPED_TEST(iir_thirdband_saturation, FullScaleDriveNeverWrapsInside) {
        drives_never_wrap<TypeParam, iir_phase::nonlinear>();
    }

    // @relation(CAT-IIR-THIRDBAND-008, scope=function)
    TYPED_TEST(iir_thirdband_saturation, NearLinearFullScaleDriveNeverWrapsInside) {
        drives_never_wrap<TypeParam, iir_phase::near_linear>();
    }

    // ---- Each joint's worst case ---------------------------------------------------------------

    /// What every joint of the double stage holds after each frame of an impulse at `at`: one row a
    /// frame, a joint a column, in full scales.
    template <typename Oracle>
    std::vector<std::vector<double>> joint_responses(std::size_t frames, std::size_t at) {
        using chain_t = catenae::chain<Oracle>;
        m::instance<chain_t>             c;
        std::vector<std::vector<double>> rows;
        double                           sink[3] = {};
        for (std::size_t n = 0; n < frames; ++n) {
            const double x = n == at ? 1.0 : 0.0;
            static_cast<void>(c.process(&x, 1, sink));
            const auto& joints = chain_t::template stage_state<0>(c.state()).joints;
            rows.emplace_back(joints.begin(), joints.end());
        }
        return rows;
    }

    /// The drive that brings joint `j` to its largest value at the last of `r`'s frames: full
    /// scale in the sign of the joint's response read backwards, a path frame apart, an impulse at
    /// `at` having drawn `r`; the frames of the other paths are silent. The stage repeats itself
    /// every `period` input frames, so an impulse `period` frames later draws `r` as much later.
    template <typename V>
    std::vector<V> worst_drive(const std::vector<std::vector<double>>& r, std::size_t j, std::size_t at,
                               std::size_t period, double sign) {
        const std::size_t frames = r.size();
        std::vector<V>    x(frames, V{0});
        for (std::size_t i = at; i < frames; i += period) {
            const double g = r[frames - 1 - (i - at)][j];
            x[i]           = m::from_unit<V>(g < 0.0 ? -sign : sign);
        }
        return x;
    }

    /// The sum of a joint's response magnitudes a path frame apart: what its worst drive reaches.
    double worst_level(const std::vector<std::vector<double>>& r, std::size_t j, std::size_t at, std::size_t period) {
        double sum = 0.0;
        for (std::size_t i = at; i < r.size(); i += period) {
            sum += std::fabs(r[r.size() - 1 - (i - at)][j]);
        }
        return sum;
    }

    /// One joint of one stage on `x`, its own worst drive in one sign: it reaches `level`, what its
    /// response's magnitudes sum to, it is the double stage's joint on the same drive, so it has
    /// not wrapped, and no joint passes 8 full scales on the way. From there zeros leave every
    /// joint exactly zero within the stage's tail.
    //
    // Out of line. Inlined into its caller, Hexagon's clang 19.1.5 at -O3 kept the frame count of
    // `process`, 1, in a register it had since overwritten, and the stage wrote past `sink` (CI run
    // 47545252804; the same source passes with that back end's optimizations off).
    template <typename Shape>
    CATENAE_NOINLINE void
    joint_holds_its_worst_case(const std::vector<typename Shape::stage::input_port::value_type>& x, std::size_t j,
                               double level, double& largest) {
        using v        = typename Shape::stage::input_port::value_type;
        using stage    = typename Shape::stage;
        using chain_t  = catenae::chain<stage>;
        using oracle_t = catenae::chain<typename Shape::oracle>;
        m::instance<chain_t>  c;
        m::instance<oracle_t> ref;
        v                     sink[3]  = {};
        double                dsink[3] = {};
        double                peak     = 0.0;
        for (std::size_t n = 0; n < x.size(); ++n) {
            const double xd = m::to_unit(x[n]);
            static_cast<void>(c.process(&x[n], 1, sink));
            static_cast<void>(ref.process(&xd, 1, dsink));
            peak = std::max(peak, m::peak_of(chain_t::template stage_state<0>(c.state()).joints));
        }
        const auto&  joints = chain_t::template stage_state<0>(c.state()).joints;
        const auto&  wanted = oracle_t::template stage_state<0>(ref.state()).joints;
        const double got    = static_cast<double>(joints[j]) / k_joint_unit<v>;
        ASSERT_LT(peak / k_joint_unit<v>, 8.0) << "three guard bits, joint " << j;
        ASSERT_NEAR(got, wanted[j], 1e-5) << "joint " << j << " is the double stage's";
        // The rail below full scale by an LSB, and the response cut at the drive's length.
        ASSERT_NEAR(std::fabs(got), level, 1e-3 * level) << "joint " << j << " at its worst case";
        largest                  = std::max(largest, std::fabs(got));
        const std::size_t tail   = stage::tail_frames();
        std::size_t       silent = 0;
        const v           zero{};
        while (!all_zero(joints) && silent <= tail) {
            static_cast<void>(c.process(&zero, 1, sink));
            ++silent;
        }
        ASSERT_LE(silent, tail) << "joint " << j << " is silent within the tail after its worst case";
    }

    /// Every joint of one stage driven to its own worst case, in both signs.
    template <typename S, typename Profile, std::uint32_t Divisor, iir_phase Phase>
    void every_joint_holds_its_worst_case(double& largest) {
        using v = catenae::storage_t<S>;
        for_each_shape<S, Profile, Divisor, Phase>([&largest](auto sh) {
            using shape_t = decltype(sh);
            using oracle  = typename shape_t::oracle;
            // Long enough that what a response still holds is far below the comparison.
            const std::size_t frames = oracle::practical_tail_frames() + 3 * shape_t::period;
            for (std::size_t at = 0; at < shape_t::period; ++at) {
                const std::vector<std::vector<double>> r = joint_responses<oracle>(frames, at);
                for (std::size_t j = 0; j < r.front().size(); ++j) {
                    const double level = worst_level(r, j, at, shape_t::period);
                    if (level <= 0.0) {
                        continue; // a joint of another path: this frame never reaches it
                    }
                    for (const double sign : {1.0, -1.0}) {
                        joint_holds_its_worst_case<shape_t>(worst_drive<v>(r, j, at, shape_t::period, sign), j, level,
                                                            largest);
                        if (::testing::Test::HasFatalFailure()) {
                            return;
                        }
                    }
                }
            }
        });
    }

    template <typename S, typename Profile, iir_phase Phase>
    double profile_holds_its_worst_cases() {
        double largest = 0.0;
        every_joint_holds_its_worst_case<S, Profile, 1, Phase>(largest);
        if (k_every_design) {
            every_joint_holds_its_worst_case<S, Profile, 2, Phase>(largest);
            every_joint_holds_its_worst_case<S, Profile, 4, Phase>(largest);
            every_joint_holds_its_worst_case<S, Profile, 8, Phase>(largest);
        }
        return largest;
    }

    /// The largest joint of each profile at its own worst case, printed; transparent's is returned.
    template <typename S, iir_phase Phase>
    double every_profile_holds_its_worst_cases() {
        const double se = profile_holds_its_worst_cases<S, catenae::super_economy, Phase>();
        const double ec = profile_holds_its_worst_cases<S, catenae::economy, Phase>();
        const double ba = profile_holds_its_worst_cases<S, catenae::balanced, Phase>();
        const double tr = profile_holds_its_worst_cases<S, catenae::transparent, Phase>();
        std::printf("[ measured ] %s %s: the largest joint at its own worst case is %.3f (super_economy), %.3f "
                    "(economy), %.3f (balanced) and %.3f (transparent) of full scale (limit 8)\n",
                    k_phase<Phase>, k_format<S>, se, ec, ba, tr);
        return tr;
    }

    // The headroom judged by each joint's own worst input, not by a drive chosen beforehand: the
    // largest any joint can be made is the sum of its response's magnitudes.
    // @relation(CAT-IIR-THIRDBAND-008, scope=function)
    TYPED_TEST(iir_thirdband_saturation, EveryJointHoldsItsWorstCaseBelowEightFullScales) {
        const double tr = every_profile_holds_its_worst_cases<TypeParam, iir_phase::nonlinear>();
        EXPECT_GT(tr, 4.0) << "transparent's worst joint passes two guard bits: the third is needed";
    }

    // A near-linear path's joints are its second-order sections' inputs and outputs, one and two
    // path frames ago.
    // @relation(CAT-IIR-THIRDBAND-008, scope=function)
    TYPED_TEST(iir_thirdband_saturation, EveryNearLinearJointHoldsItsWorstCaseBelowEightFullScales) {
        static_cast<void>(every_profile_holds_its_worst_cases<TypeParam, iir_phase::near_linear>());
    }

    // ---- The floor ---------------------------------------------------------------------------

    /// A -1 dBFS sine through a fixed stage against the double stage fed the same rounded frames:
    /// the error's RMS in dB re full scale.
    template <typename Shape>
    double floor_db() {
        using v                  = typename Shape::stage::input_port::value_type;
        const double         amp = std::pow(10.0, -1.0 / 20.0);
        const std::vector<v> xq  = m::sine<v>(6000, 0.0123, amp);
        std::vector<double>  xd(xq.size());
        for (std::size_t i = 0; i < xq.size(); ++i) {
            xd[i] = m::to_unit(xq[i]);
        }
        m::instance<catenae::chain<typename Shape::stage>>  q;
        m::instance<catenae::chain<typename Shape::oracle>> d;
        const std::vector<v>                                y  = q.run(xq);
        const std::vector<double>                           yd = d.run(xd);
        double                                              e2 = 0.0;
        for (std::size_t i = 0; i < y.size(); ++i) {
            const double e = m::to_unit(y[i]) - yd[i];
            e2 += e * e;
        }
        return 10.0 * std::log10(e2 / static_cast<double>(y.size()));
    }

    template <typename S, typename Profile, iir_phase Phase>
    double profile_floor_db() {
        return std::max({floor_db<shape<S, 1, Profile, 1, Phase>>(), floor_db<shape<S, 3, Profile, 1, Phase>>(),
                         floor_db<shape<S, 1, Profile, 4, Phase>>(), floor_db<shape<S, 3, Profile, 8, Phase>>()});
    }

    template <typename S, iir_phase Phase>
    void the_floor_is_the_outputs_rounding() {
        const double worst = std::max(
            {profile_floor_db<S, catenae::super_economy, Phase>(), profile_floor_db<S, catenae::economy, Phase>(),
             profile_floor_db<S, catenae::balanced, Phase>(), profile_floor_db<S, catenae::transparent, Phase>()});
        std::printf("[ measured ] %s %s floor against the double stage: %.1f dB RMS at worst\n", k_phase<Phase>,
                    k_format<S>, worst);
        EXPECT_LE(worst, sizeof(catenae::storage_t<S>) == 2 ? -96.0 : -192.0);
    }

    // The nonlinear stage's error against the double stage is the output's own rounding (uniform
    // rounding is -101.1 dB RMS re full scale in Q15 and -197.4 dB in Q31), the recursion and its
    // third guard bit adding nothing measurable.
    // @relation(CAT-IIR-THIRDBAND-001, scope=function)
    TYPED_TEST(iir_thirdband_saturation, TheFloorIsTheOutputsOwnRounding) {
        the_floor_is_the_outputs_rounding<TypeParam, iir_phase::nonlinear>();
    }

    /// A coefficient as the fixed formats hold it: rounded to `bits` fraction bits.
    double held(double c, int bits) {
        return std::nearbyint(std::ldexp(c, bits)) / std::ldexp(1.0, bits);
    }

    /// Path p of a near-linear design over a path signal, in double: the pad, the second-order
    /// sections y = c2 (x - y2) + c1 (x1 - y1) + x2 and the first-order one y = x1 + a (x - y1),
    /// their coefficients the design's, or as the fixed formats hold them (Q2.30 and Q0.31).
    template <typename Design>
    std::vector<double> near_linear_path(const std::vector<double>& x, std::size_t p, bool as_held) {
        const std::size_t   delay = p == 0 ? Design::delay : Design::pad[p - 1];
        std::vector<double> y(x.size(), 0.0);
        for (std::size_t n = delay; n < x.size(); ++n) {
            y[n] = x[n - delay];
        }
        if (p == 0) {
            return y;
        }
        const std::size_t at = p == 1 ? 0 : Design::order[0];
        const std::size_t n2 = Design::order[p - 1] / 2;
        for (std::size_t i = 0; i <= n2; ++i) {
            const bool second = i < n2;
            if (!second && Design::order[p - 1] % 2 == 0) {
                break;
            }
            const double c1 = Design::sections[at + 2 * i];
            const double c2 = second ? Design::sections[at + 2 * i + 1] : 0.0;
            const double h1 = as_held ? held(c1, second ? 30 : 31) : c1;
            const double h2 = as_held ? held(c2, 30) : c2;
            double       x1 = 0.0;
            double       x2 = 0.0;
            double       y1 = 0.0;
            double       y2 = 0.0;
            for (double& v : y) {
                const double in  = v;
                const double out = second ? h2 * (in - y2) + h1 * (x1 - y1) + x2 : x1 + h1 * (in - y1);
                x2               = x1;
                x1               = in;
                y2               = y1;
                y1               = out;
                v                = out;
            }
        }
        return y;
    }

    /// The near-linear interpolator's error on a -1 dBFS sine, in dB RMS re full scale, against
    /// the card's formula in double over the design's coefficients, and over them as held.
    struct near_linear_floor {
        double design;
        double held;
    };

    template <typename S, typename Profile, std::uint32_t Divisor>
    near_linear_floor near_linear_floor_db() {
        using stage              = catenae::iir_up3<S, 1, Profile, Divisor, iir_phase::near_linear>;
        using v                  = catenae::storage_t<S>;
        const double         amp = std::pow(10.0, -1.0 / 20.0);
        const std::vector<v> xq  = m::sine<v>(k_drive_frames * 5, 0.0123, amp);
        std::vector<double>  xd(xq.size());
        for (std::size_t i = 0; i < xq.size(); ++i) {
            xd[i] = m::to_unit(xq[i]);
        }
        m::instance<catenae::chain<stage>> q;
        const std::vector<v>               y    = q.run(xq);
        double                             e[2] = {0.0, 0.0};
        for (std::size_t r = 0; r < 2; ++r) {
            for (std::size_t k = 0; k < 3; ++k) {
                const std::vector<double> a = near_linear_path<typename stage::design>(xd, k, r == 1);
                for (std::size_t n = 0; n < xd.size(); ++n) {
                    const double d = m::to_unit(y[3 * n + k]) - a[n];
                    e[r] += d * d;
                }
            }
        }
        const auto count = static_cast<double>(y.size());
        return {10.0 * std::log10(e[0] / count), 10.0 * std::log10(e[1] / count)};
    }

    // The near-linear stage against the card's formula in double. Over the coefficients as the
    // format holds them the error is the output's own rounding at every design, path 0's frames
    // exact: the sections and their third guard bit add nothing measurable. Over the design's own
    // coefficients Q31 shows their Q2.30 rounding at the longest design, transparent's at divisor
    // 1 (orders 19 and 18), about 13 dB above its rounding; Q15's rounding hides it.
    // @relation(CAT-IIR-THIRDBAND-001, scope=function)
    TYPED_TEST(iir_thirdband_saturation, ANearLinearFloorIsTheOutputsRoundingAndItsCoefficients) {
        using s                           = TypeParam;
        const bool              wide      = sizeof(catenae::storage_t<s>) == 4;
        const near_linear_floor floors[6] = {
            near_linear_floor_db<s, catenae::super_economy, 1>(), near_linear_floor_db<s, catenae::economy, 1>(),
            near_linear_floor_db<s, catenae::balanced, 1>(),      near_linear_floor_db<s, catenae::transparent, 1>(),
            near_linear_floor_db<s, catenae::transparent, 2>(),   near_linear_floor_db<s, catenae::economy, 8>(),
        };
        for (const near_linear_floor& f : floors) {
            EXPECT_LE(f.held, wide ? -196.0 : -100.0);
            EXPECT_LE(f.design, wide ? -184.0 : -100.0);
        }
        EXPECT_LE(floors[4].design, wide ? -196.0 : -100.0) << "transparent at divisor 2: the output's rounding";
        if (wide) {
            EXPECT_GT(floors[3].design, floors[3].held + 6.0) << "transparent at divisor 1 shows its coefficients";
        }
        std::printf("[ measured ] near-linear %s up, against the formula in double over the design's coefficients "
                    "and over them as held: %.1f and %.1f (super_economy), %.1f and %.1f (economy), %.1f and %.1f "
                    "(balanced), %.1f and %.1f dB RMS (transparent) at divisor 1; %.1f and %.1f at transparent's "
                    "divisor 2\n",
                    k_format<s>, floors[0].design, floors[0].held, floors[1].design, floors[1].held, floors[2].design,
                    floors[2].held, floors[3].design, floors[3].held, floors[4].design, floors[4].held);
    }

    // ---- Silence afterwards --------------------------------------------------------------------

    /// After a full-scale drive, zeros leave every joint exactly zero within the stage's tail (no
    /// zero-input limit cycle: floor truncation in the first-order sections, and in the near-linear
    /// stage's second-order ones at these designs), and after the whole tail the latches and the
    /// rings as well.
    template <typename S, typename Profile, std::uint32_t Divisor, iir_phase Phase>
    void zero_within_the_tail(std::size_t& margin) {
        using v = catenae::storage_t<S>;
        for_each_shape<S, Profile, Divisor, Phase>([&margin](auto sh) {
            using stage   = typename decltype(sh)::stage;
            using chain_t = catenae::chain<stage>;
            for (const std::vector<v>& x : drives<v>()) {
                m::instance<chain_t> c;
                static_cast<void>(c.run(x));
                const auto&       st     = chain_t::template stage_state<0>(c.state());
                const std::size_t tail   = stage::tail_frames();
                std::size_t       frames = 0;
                const v           zero{};
                v                 sink[3] = {};
                while (!all_zero(st.joints) && frames <= tail) {
                    static_cast<void>(c.process(&zero, 1, sink));
                    ++frames;
                }
                ASSERT_LE(frames, tail) << "divisor " << Divisor;
                margin = std::min(margin, tail - frames);
                c.skip_zeros(tail - frames);
                ASSERT_TRUE(all_zero(st.joints)) << "divisor " << Divisor;
                if (!decltype(sh)::is_up) {
                    ASSERT_TRUE(all_zero(st.latch)) << "divisor " << Divisor;
                }
                ASSERT_TRUE(all_zero(st.ring)) << "divisor " << Divisor;
            }
        });
    }

    template <typename S, typename Profile, iir_phase Phase>
    void profile_is_zero_within_its_tails(std::size_t& margin) {
        zero_within_the_tail<S, Profile, 1, Phase>(margin);
        zero_within_the_tail<S, Profile, 2, Phase>(margin);
        zero_within_the_tail<S, Profile, 4, Phase>(margin);
        zero_within_the_tail<S, Profile, 8, Phase>(margin);
    }

    template <typename S, iir_phase Phase>
    void every_state_is_zero_within_its_tail() {
        std::size_t margin = std::numeric_limits<std::size_t>::max();
        profile_is_zero_within_its_tails<S, catenae::super_economy, Phase>(margin);
        profile_is_zero_within_its_tails<S, catenae::economy, Phase>(margin);
        profile_is_zero_within_its_tails<S, catenae::balanced, Phase>(margin);
        profile_is_zero_within_its_tails<S, catenae::transparent, Phase>(margin);
        const unsigned slack = m::printable(margin);
        std::printf("[ measured ] %s %s: every joint reaches exactly zero inside its tail (least slack %u frames)\n",
                    k_phase<Phase>, k_format<S>, slack);
    }

    // @relation(CAT-IIR-THIRDBAND-002, scope=function)
    TYPED_TEST(iir_thirdband_saturation, AfterFullScaleDriveTheStateIsZeroWithinTheTail) {
        every_state_is_zero_within_its_tail<TypeParam, iir_phase::nonlinear>();
    }

    // The question D57 left to this stage: a second-order section in fixed point may hold a
    // zero-input limit cycle. At these designs and three guard bits none does, after any drive
    // of the battery here and, in EveryNearLinearJointHoldsItsWorstCaseBelowEightFullScales, after
    // each joint's own worst one.
    // @relation(CAT-IIR-THIRDBAND-008, scope=function)
    TYPED_TEST(iir_thirdband_saturation, NoNearLinearSectionCyclesAfterFullScaleDrive) {
        every_state_is_zero_within_its_tail<TypeParam, iir_phase::near_linear>();
    }

} // namespace
