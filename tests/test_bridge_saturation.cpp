/// @file test_bridge_saturation.cpp
/// @brief bridge at full scale in the fixed formats: a sum past a rail saturates and never wraps,
/// DC at either rail comes out at it, and a tie at the one rounding rounds up.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap at 4496888 (NOTICE.md): bridge/tests/test_converter_fixed_point.cpp
// (FullScaleSineDoesNotWrapQ15, DcEveryPhase*, ImpulseTiesRoundHalfUp) and, for noise at the rails,
// which its bridge did not have, rational/tests/test_fixed_point.cpp
// (FullScaleNoiseSaturatesNeverWraps, FullScaleDcIsExactFromEveryPhase), as tests of catenae's
// stage in Q15, Q31 and Q4.27. A word is read as a fraction of its storage's full scale, 2^15 or
// 2^31, whatever its format's binary point: saturation is the word's.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/bridge.h"
#include "catenae/profile.h"
#include "catenae_test/analysis.h"
#include "test_bridge_drive.h"

namespace {

    namespace an = catenae_test::analysis;
    namespace bd = catenae_test::bridge_drive;

#if defined(CATENAE_TEST_EMULATED)
    constexpr std::size_t sine_frames  = std::size_t{1} << 12; // under an emulator, an eighth
    constexpr std::size_t noise_frames = 512;                  // and a quarter: the golden model is software double
#else
    constexpr std::size_t sine_frames  = std::size_t{1} << 15; // SampleRateTap's
    constexpr std::size_t noise_frames = 2048;                 // SampleRateTap's
#endif

    template <typename T>
    class bridge_saturation_formats : public ::testing::Test {};

    using fixed_formats = ::testing::Types<catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(bridge_saturation_formats, fixed_formats, );

    template <typename S>
    const char* format_name() {
        // One return: MSVC calls a return after an `if constexpr` that returned unreachable.
        return std::is_same<S, catenae::q15>::value ? "Q15" : (std::is_same<S, catenae::q31>::value ? "Q31" : "Q4.27");
    }

    /// One LSB of the storage V as a fraction of its full scale.
    template <typename V>
    constexpr double lsb = 1.0 / -static_cast<double>(std::numeric_limits<V>::min());

    /// A sine of `drive` of the word's full scale at 1 kHz through the economy stage at `Ratio`:
    /// the largest second difference past the fill, as a fraction of full scale, against a clean
    /// sine's.
    template <typename S, typename Ratio>
    void a_sine_does_not_wrap(double drive) {
        using stage              = catenae::bridge<S, 1, Ratio>;
        using v                  = catenae::storage_t<S>;
        const double   top       = static_cast<double>(std::numeric_limits<v>::max());
        const double   cycles_in = 1000.0 / bd::input_rate<Ratio>;
        std::vector<v> x(sine_frames);
        for (std::size_t i = 0; i < x.size(); ++i) {
            x[i] = catenae::round_sat<v>(drive * top * std::sin(2.0 * an::pi * cycles_in * static_cast<double>(i)));
        }
        const std::vector<v> y     = bd::converted<stage>(x);
        const double         omega = 2.0 * an::pi * 1000.0 / bd::output_rate<Ratio>;
        const double         bound = 1.5 * drive * omega * omega + 4.0 * lsb<v>;
        double               worst = 0.0;
        double               peak  = 0.0;
        for (std::size_t n = bd::fill<stage>; n + 1 < y.size(); ++n) {
            const double d2 = bd::of_full_scale(y[n + 1]) - 2.0 * bd::of_full_scale(y[n]) + bd::of_full_scale(y[n - 1]);
            worst           = std::max(worst, std::fabs(d2));
            peak            = std::max(peak, std::fabs(bd::of_full_scale(y[n])));
        }
        EXPECT_LT(worst, bound) << Ratio::up << "/" << Ratio::down << " at " << drive;
        EXPECT_GT(peak, 0.98 * drive) << "the drive reaches the output";
        std::printf("[ measured ] bridge %3u/%3u economy %-5s sine at %.2f of full scale: peak %.6f, worst second "
                    "difference %.5f (bound %.5f; a wrap is about 2)\n",
                    static_cast<unsigned>(Ratio::up), static_cast<unsigned>(Ratio::down), format_name<S>(), drive, peak,
                    worst, bound);
    }

    // A 1 kHz sine at 0.99 of full scale, and at full scale, where the passband's ripple carries the
    // peaks to the rail: the output's second difference stays a clean sine's, A w^2 (held at 1.5
    // times, and 4 LSB for the rounding), where one wrapped frame would make it about 2.
    // SampleRateTap's FullScaleSineDoesNotWrapQ15 (0.99, going down), here in each fixed format and
    // each direction.
    // @relation(CAT-BRIDGE-010, scope=function)
    TYPED_TEST(bridge_saturation_formats, AFullScaleSineNeverWraps) {
        a_sine_does_not_wrap<TypeParam, bd::down>(0.99);
        a_sine_does_not_wrap<TypeParam, bd::up>(0.99);
        a_sine_does_not_wrap<TypeParam, bd::down>(1.0);
        a_sine_does_not_wrap<TypeParam, bd::up>(1.0);
    }

    /// `frames` frames at one rail of V or the other, by xorshift32: the densest drive there is.
    template <typename V>
    std::vector<V> rails(std::size_t frames) {
        std::vector<V> x(frames);
        std::uint32_t  s = 0x9E3779B9u;
        for (V& w : x) {
            s ^= s << 13;
            s ^= s >> 17;
            s ^= s << 5;
            w = (s & 1u) != 0 ? std::numeric_limits<V>::max() : std::numeric_limits<V>::min();
        }
        return x;
    }

    /// The most a fixed stage's rows can move a sum of frames within full scale from the golden
    /// stage's: over the phases, the largest sum of |c_q / unity - c| along a row.
    template <typename Fixed, typename Golden>
    double coefficient_error() {
        using tr     = catenae::sample_traits<typename Fixed::input_port::value_type>;
        double worst = 0.0;
        for (std::size_t p = 0; p < Fixed::rate_ratio.up; ++p) {
            double sum = 0.0;
            for (std::size_t k = 0; k < Fixed::row_length(); ++k) {
                sum += std::fabs(static_cast<double>(Fixed::coefficient(p, k)) / tr::coeff_scale
                                 - Golden::coefficient(p, k));
            }
            worst = std::max(worst, sum);
        }
        return worst;
    }

    /// What the fixed stage wrote against the golden stage's output on the same frames.
    struct saturation {
        double      worst; ///< the largest |q - clamp(d)|, as a fraction of full scale
        std::size_t high;  ///< outputs the golden model has past the upper rail by more than the bound
        std::size_t low;   ///< and past the lower
        std::size_t stray; ///< of those, the outputs that are not exactly the rail
    };

    template <typename V>
    saturation compare(const std::vector<V>& q, const std::vector<double>& d, double bound) {
        const double hi = bd::of_full_scale(std::numeric_limits<V>::max());
        saturation   s{0.0, 0, 0, 0};
        for (std::size_t n = 0; n < q.size(); ++n) {
            s.worst = std::max(s.worst, std::fabs(bd::of_full_scale(q[n]) - std::min(std::max(d[n], -1.0), hi)));
            if (d[n] > hi + bound) {
                ++s.high;
                s.stray += q[n] != std::numeric_limits<V>::max() ? 1u : 0u;
            }
            if (d[n] < -1.0 - bound) {
                ++s.low;
                s.stray += q[n] != std::numeric_limits<V>::min() ? 1u : 0u;
            }
        }
        return s;
    }

    /// Noise at the rails through the stage of S at `Ratio` and `Profile`, against the double
    /// stage's output on the same frames, clamped to the word's range.
    template <typename S, typename Ratio, typename Profile>
    void noise_at_the_rails_saturates(const char* name) {
        using fixed            = catenae::bridge<S, 1, Ratio, Profile>;
        using golden           = catenae::bridge<double, 1, Ratio, Profile>;
        using v                = catenae::storage_t<S>;
        const std::vector<v> x = rails<v>(noise_frames);
        std::vector<double>  xd(x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            xd[i] = bd::of_full_scale(x[i]);
        }
        const std::vector<v>      q = bd::converted<fixed>(x);
        const std::vector<double> d = bd::converted<golden>(xd);
        ASSERT_EQ(q.size(), d.size());
        // The fixed sum is exact before its one rounding (Q31's products each drop less than 2^-14
        // of an LSB), so it is within the rows' error and half an LSB of the golden sum, and a
        // clamp brings two values no further apart: the bound is the arithmetic's, not a measurement.
        const double     bound = coefficient_error<fixed, golden>() + lsb<v>;
        const saturation s     = compare(q, d, bound);
        EXPECT_LT(s.worst, bound) << name;
        EXPECT_LT(s.worst, sizeof(v) == 2 ? 2e-3 : 1e-7) << name << ": SampleRateTap's threshold for a rational stage";
        EXPECT_GT(s.high, 0u) << name << ": the drive passes the upper rail";
        EXPECT_GT(s.low, 0u) << name << ": the drive passes the lower rail";
        EXPECT_EQ(s.stray, 0u) << name << ": a sum past a rail is the rail";
        if constexpr (!std::is_same<S, catenae::q31>::value && std::is_same<v, std::int32_t>::value) {
            using as_q31 = catenae::bridge<catenae::q31, 1, Ratio, Profile>;
            EXPECT_TRUE(q == bd::converted<as_q31>(x)) << name << ": Q31's words";
        }
        const std::size_t past = s.high + s.low;
        std::printf("[ measured ] bridge %-19s %-5s noise at the rails: worst |q - clamp(double)| %.3e (bound %.3e; "
                    "a wrap is about 2), %u of %u outputs past a rail\n",
                    name, format_name<S>(), s.worst, bound, static_cast<unsigned>(past),
                    static_cast<unsigned>(q.size()));
    }

    // Frames at either rail at random, the densest drive: a window's sum passes full scale by the
    // filter's overshoot on more than a third of the outputs. Each output is the double stage's on
    // the same frames, clamped to the word's range, within what the rows' quantization can move a
    // sum and one LSB; an output the double stage has past a rail by more than that is the rail
    // exactly; and Q4.27 writes Q31's words. A wrap would land about 2 away. Measured worst over the
    // hosted legs' 2,048 frames: 6.8e-4 in Q15 (transparent going up, where the bound is 1.5e-3) and
    // 1.3e-8 in Q31 (transparent going down, 5.0e-8), inside the 2e-3 and 1e-7 SampleRateTap held
    // its rational stages to. The bridge equivalent of its rational
    // FullScaleNoiseSaturatesNeverWraps, at that test's two profiles.
    // @relation(CAT-BRIDGE-010, scope=function)
    TYPED_TEST(bridge_saturation_formats, NoiseAtTheRailsSaturatesAndNeverWraps) {
        noise_at_the_rails_saturates<TypeParam, bd::down, catenae::economy>("down at economy");
        noise_at_the_rails_saturates<TypeParam, bd::up, catenae::economy>("up at economy");
        noise_at_the_rails_saturates<TypeParam, bd::down, catenae::transparent>("down at transparent");
        noise_at_the_rails_saturates<TypeParam, bd::up, catenae::transparent>("up at transparent");
    }

    /// DC at `level` through the stage: the outputs past the fill, two superblocks of them, that
    /// are not `level`.
    template <typename S, typename Ratio, typename Profile>
    std::size_t outputs_off_dc(catenae::storage_t<S> level) {
        using stage = catenae::bridge<S, 1, Ratio, Profile>;
        const std::vector<catenae::storage_t<S>> x(stage::row_length() + 2 * Ratio::down + 8, level);
        const std::vector<catenae::storage_t<S>> y = bd::converted<stage>(x);
        EXPECT_GE(y.size(), bd::fill<stage> + 2 * Ratio::up) << "every phase twice";
        std::size_t off = 0;
        for (std::size_t n = bd::fill<stage>; n < y.size(); ++n) {
            off += y[n] != level ? 1u : 0u;
        }
        return off;
    }

    template <typename S, typename Profile>
    void dc_at_either_rail_is_exact(const char* name) {
        using v = catenae::storage_t<S>;
        EXPECT_EQ((outputs_off_dc<S, bd::up, Profile>(std::numeric_limits<v>::max())), 0u) << name << " up";
        EXPECT_EQ((outputs_off_dc<S, bd::up, Profile>(std::numeric_limits<v>::min())), 0u) << name << " up";
        EXPECT_EQ((outputs_off_dc<S, bd::down, Profile>(std::numeric_limits<v>::max())), 0u) << name << " down";
        EXPECT_EQ((outputs_off_dc<S, bd::down, Profile>(std::numeric_limits<v>::min())), 0u) << name << " down";
    }

    // DC at the upper rail and at the lower comes out at it exactly, at every phase of two
    // superblocks once the window has filled, in each direction at every profile: every row sums to
    // the format's unity exactly, and the one rounding lands on the input's word (Q31's products
    // lose under T / 2^14 of an LSB together). SampleRateTap's DcEveryPhaseQ15Down, DcEveryPhaseQ15Up
    // and DcEveryPhaseQ31Down, which held the upper rail within 1.5 LSB at economy, and its rational
    // FullScaleDcIsExactFromEveryPhase, which has both rails exact.
    // @relation(CAT-BRIDGE-002, scope=function)
    TYPED_TEST(bridge_saturation_formats, DcAtEitherRailIsExactAtEveryPhase) {
        dc_at_either_rail_is_exact<TypeParam, catenae::super_economy>("super_economy");
        dc_at_either_rail_is_exact<TypeParam, catenae::economy>("economy");
        dc_at_either_rail_is_exact<TypeParam, catenae::balanced>("balanced");
        dc_at_either_rail_is_exact<TypeParam, catenae::transparent>("transparent");
    }

    /// floor((a + den / 2) / den) saturated to V: an accumulator rounded half up, written without
    /// the traits' finalize.
    template <typename V>
    V rounded_half_up(std::int64_t a, std::int64_t den) {
        const std::int64_t biased = a + den / 2;
        const std::int64_t below  = ((biased % den) + den) % den;
        return catenae::clamp_sat<V>((biased - below) / den);
    }

    /// What an impulse of `amplitude` through the economy stage at `Ratio` exercises.
    struct tie_count {
        std::size_t ties;  ///< outputs whose one product is exactly half an LSB past a word
        std::size_t wrong; ///< outputs that are not that product rounded half up
    };

    template <typename S, typename Ratio>
    tie_count impulse_ties(catenae::storage_t<S> amplitude) {
        using stage                 = catenae::bridge<S, 1, Ratio>;
        using v                     = catenae::storage_t<S>;
        using tr                    = catenae::sample_traits<v>;
        constexpr std::size_t  l    = Ratio::up;
        constexpr std::size_t  m    = Ratio::down;
        constexpr std::size_t  taps = stage::row_length();
        constexpr std::int64_t den  = std::int64_t{1} << tr::finalize_shift;
        std::vector<v>         x(taps + 4, v{0});
        x[0]                   = amplitude;
        const std::vector<v> y = bd::converted<stage>(x);
        tie_count            c{0, 0};
        for (std::size_t n = 0; n < y.size(); ++n) {
            const std::size_t back = n * m / l; // the impulse is `back` frames before output n's newest
            v                 want = v{0};
            if (back < taps) {
                const std::int64_t p =
                    tr::mac(typename tr::accum{}, amplitude, stage::coefficient((n * m) % l, taps - 1 - back));
                c.ties += ((p % den) + den) % den == den / 2 ? 1u : 0u;
                want = rounded_half_up<v>(p, den);
            }
            c.wrong += y[n] != want ? 1u : 0u;
        }
        return c;
    }

    // The direction of the one rounding's tie. An impulse leaves each output one product, and at a
    // quarter of full scale (2^13 in Q15, 2^29 in a 32-bit word, whose products drop 16 bits first)
    // that product's discarded bits are exactly one half for every odd coefficient: every such
    // output is a tie, and rounds up. The oracle is the test's own rounding of the traits' product,
    // not the traits' finalize, so a rounding that took ties the other way fails here; noise and DC
    // never land on one. It is also the stage's structure in the fixed formats: every output is one
    // stored coefficient's product, so the schedule, the rows, the history and their alignment are
    // each checked bit for bit. SampleRateTap's ImpulseTiesRoundHalfUp.
    // @relation(CAT-BRIDGE-010, scope=function)
    TYPED_TEST(bridge_saturation_formats, ATieAtTheOneRoundingRoundsUp) {
        using v                   = catenae::storage_t<TypeParam>;
        const v         amplitude = static_cast<v>(std::int64_t{1} << (std::numeric_limits<v>::digits - 2));
        const tie_count down      = impulse_ties<TypeParam, bd::down>(amplitude);
        const tie_count up        = impulse_ties<TypeParam, bd::up>(amplitude);
        EXPECT_EQ(down.wrong, 0u);
        EXPECT_EQ(up.wrong, 0u);
        EXPECT_GE(down.ties, 1u) << "no tie was exercised: the amplitude does not probe the rounding";
        EXPECT_GE(up.ties, 1u) << "no tie was exercised: the amplitude does not probe the rounding";
        std::printf("[ measured ] bridge economy %-5s impulse at a quarter of full scale: %u ties going down, %u "
                    "going up\n",
                    format_name<TypeParam>(), static_cast<unsigned>(down.ties), static_cast<unsigned>(up.ties));
    }

} // namespace
