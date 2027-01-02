/// @file test_biquad_fixed.cpp
/// @brief The fixed-point recursion: the integer kernel (include/catenae/detail/iir_fixed.h),
/// the biquad stage in q15, q31 and Q4.27, and the L-infinity design (include/catenae/biquad.h,
/// include/catenae/biquad_design.h).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/check.h"
#include "catenae/detail/iir_fixed.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "fixed_point.h"
#include "lowpass_table.h"

namespace {

    namespace cd = catenae::detail;
    using catenae::biquad_response;

    /// Under an emulator (the QEMU legs and Hexagon) the battery runs fewer frames, trials and
    /// starts, and its dense searches take 2^14 points rather than 2^18 and 2^20, each point a
    /// complex division a section in double: at the hosted sizes the two dense-search tests took
    /// more than 16 minutes of the Hexagon leg's 30 (CI run 46172878419).
#if defined(CATENAE_TEST_EMULATED)
    constexpr bool k_short = true;
#else
    constexpr bool k_short = false;
#endif
    constexpr std::size_t k_frames = k_short ? 20000 : 200000;

    template <typename T>
    class fixed_formats : public ::testing::Test {};

    using formats = ::testing::Types<catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(fixed_formats, formats, );

    // ---- An exact 128-bit integer, the test's own: the reference the ladders are held to ----

    /// A signed 128-bit value as two words, two's complement.
    struct wide {
        std::uint64_t hi;
        std::uint64_t lo;
    };

    wide from(std::int64_t v) {
        return {v < 0 ? ~std::uint64_t{0} : 0u, static_cast<std::uint64_t>(v)};
    }

    wide add(wide a, wide b) {
        const std::uint64_t lo = a.lo + b.lo;
        return {a.hi + b.hi + (lo < a.lo ? 1u : 0u), lo};
    }

    wide negate(wide a) {
        return add({~a.hi, ~a.lo}, from(1));
    }

    bool negative(wide a) {
        return (a.hi >> 63u) != 0u;
    }

    /// |a| x |b| for magnitudes below 2^64, by 32-bit limbs.
    wide product(std::uint64_t a, std::uint64_t b) {
        const std::uint64_t a0 = a & 0xffffffffu, a1 = a >> 32u, b0 = b & 0xffffffffu, b1 = b >> 32u;
        const std::uint64_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
        const std::uint64_t mid = (p00 >> 32u) + (p01 & 0xffffffffu) + (p10 & 0xffffffffu);
        return {p11 + (p01 >> 32u) + (p10 >> 32u) + (mid >> 32u), (mid << 32u) | (p00 & 0xffffffffu)};
    }

    std::uint64_t magnitude(std::int64_t v) {
        return v < 0 ? ~static_cast<std::uint64_t>(v) + 1u : static_cast<std::uint64_t>(v);
    }

    wide mul(std::int64_t a, std::int64_t b) {
        const wide p = product(magnitude(a), magnitude(b));
        return (a < 0) != (b < 0) ? negate(p) : p;
    }

    /// a / 2^s for s in 1 to 63, toward zero or toward minus infinity.
    wide shifted(wide a, unsigned s, bool toward_zero) {
        const bool neg = negative(a);
        if (neg && toward_zero) {
            const wide m = negate(a);
            return negate({m.hi >> s, (m.lo >> s) | (m.hi << (64u - s))});
        }
        // An arithmetic shift of the two words.
        const std::uint64_t fill = neg ? ~std::uint64_t{0} << (64u - s) : 0u;
        return {(a.hi >> s) | fill, (a.lo >> s) | (a.hi << (64u - s))};
    }

    /// The low word as signed: the value modulo 2^64.
    std::int64_t low64(wide a) {
        return static_cast<std::int64_t>(a.lo);
    }

    /// The section's result: (b0 v + b1 v1 + b2 v2 - a1 y1 - a2 y2) / 2^30 toward zero, exact
    /// whenever the sum fits the ladder's accumulator, 64 bits for an int32 joint and 96 for an
    /// int64 one; past it the sum is read modulo the accumulator before the rounding, then the
    /// result modulo the joint's word.
    template <typename Joint>
    Joint exact_section(const std::array<std::int64_t, 5>& j, const std::array<std::int32_t, 5>& c) {
        wide sum = from(0);
        sum      = add(sum, mul(c[0], j[0]));
        sum      = add(sum, mul(c[1], j[1]));
        sum      = add(sum, mul(c[2], j[2]));
        sum      = add(sum, mul(-static_cast<std::int64_t>(c[3]), j[3]));
        sum      = add(sum, mul(-static_cast<std::int64_t>(c[4]), j[4]));
        if constexpr (sizeof(Joint) == 4) {
            sum = from(low64(sum)); // modulo 2^64
        }
        else {
            const std::uint64_t h = sum.hi & 0xffffffffu; // modulo 2^96, sign-extended
            sum.hi                = (h & 0x80000000u) != 0u ? h | 0xffffffff00000000u : h;
        }
        const std::int64_t r = low64(shifted(sum, 30, true));
        if constexpr (sizeof(Joint) == 4) {
            return static_cast<Joint>(static_cast<std::uint32_t>(static_cast<std::uint64_t>(r)));
        }
        else {
            return r;
        }
    }

    /// The saturating section's result: the same sum, exact (five products of at most 2^94 are well
    /// inside 128 bits), / 2^30 toward zero, then clamped to the joint's range.
    template <typename Joint>
    Joint exact_saturating_section(const std::array<std::int64_t, 5>& j, const std::array<std::int32_t, 5>& c) {
        wide sum           = from(0);
        sum                = add(sum, mul(c[0], j[0]));
        sum                = add(sum, mul(c[1], j[1]));
        sum                = add(sum, mul(c[2], j[2]));
        sum                = add(sum, mul(-static_cast<std::int64_t>(c[3]), j[3]));
        sum                = add(sum, mul(-static_cast<std::int64_t>(c[4]), j[4]));
        const wide r       = shifted(sum, 30, true);
        const bool neg     = negative(r);
        const bool in_64   = neg ? r.hi == ~std::uint64_t{0} && (r.lo >> 63u) != 0u : r.hi == 0u && (r.lo >> 63u) == 0u;
        const auto largest = std::numeric_limits<Joint>::max();
        const auto least   = std::numeric_limits<Joint>::min();
        if (!in_64) {
            return neg ? least : largest;
        }
        const std::int64_t v = low64(r);
        return v > static_cast<std::int64_t>(largest)
                   ? largest
                   : (v < static_cast<std::int64_t>(least) ? least : static_cast<Joint>(v));
    }

    // ---- The model: a long-double direct form I of a design's own rounded coefficients ----

    template <std::size_t K>
    struct model {
        std::array<cd::biquad_row<long double>, K> c{};
        long double                                gain = 1;
        std::array<long double, K + 1>             s1{};
        std::array<long double, K + 1>             s2{};

        template <typename S>
        explicit model(const catenae::biquad_design<S, K>& d) {
            for (std::size_t s = 0; s < K; ++s) {
                for (std::size_t j = 0; j < 5; ++j) {
                    c[s][j] = static_cast<long double>(d.table()[s][j]) / 1073741824.0L;
                }
            }
            gain = std::ldexp(1.0L, d.gain_shift());
        }

        long double step(long double x) {
            long double v = x;
            for (std::size_t s = 0; s < K; ++s) {
                const long double o =
                    c[s][0] * v + c[s][1] * s1[s] + c[s][2] * s2[s] - c[s][3] * s1[s + 1] - c[s][4] * s2[s + 1];
                s2[s] = s1[s];
                s1[s] = v;
                v     = o;
            }
            s2[K] = s1[K];
            s1[K] = v;
            return v * gain;
        }
    };

    template <typename S>
    double full_scale() {
        return std::ldexp(1.0, catenae::format_traits<S>::fraction_bits);
    }

    /// The rms of the fixed stage less the model over white noise of `level` full scale, in dB,
    /// the first quarter left out while the transients settle.
    template <typename S, std::size_t K>
    double floor_db(const catenae::biquad_design<S, K>& d, double level, std::size_t frames) {
        using raw = catenae::storage_t<S>;
        const catenae::biquad<S, 1, K>           stage(d);
        typename catenae::biquad<S, 1, K>::state st{};
        catenae::no_workspace                    ws;
        model<K>                                 m(d);
        catenae_test::signal                     noise(11);
        const double                             fs = full_scale<S>();
        long double                              e2 = 0;
        std::size_t                              n  = 0;
        for (std::size_t i = 0; i < frames; ++i) {
            const auto x = static_cast<raw>(std::lround(level * static_cast<double>(noise.next<float>()) * fs));
            raw        y = 0;
            static_cast<void>(stage.run(st, ws, catenae::span<const raw>(&x, 1), catenae::span<raw>(&y, 1)));
            const long double want = m.step(static_cast<long double>(x) / static_cast<long double>(fs));
            if (i >= frames / 4) {
                const long double e = static_cast<long double>(y) / static_cast<long double>(fs) - want;
                e2 += e * e;
                ++n;
            }
        }
        return 10.0 * std::log10(static_cast<double>(e2 / static_cast<long double>(n)) + 1e-300);
    }

    template <typename S, std::size_t Order>
    catenae::biquad_design<S, Order / 2> butterworth_at(double fc) {
        const auto d = catenae::butterworth_design<S, Order>::from_spec(catenae::butterworth_spec{fc});
        EXPECT_TRUE(d.has_value()) << Order << " at " << fc;
        return *d;
    }

    template <typename S>
    catenae::biquad_design<S> cookbook(biquad_response r, double f0, double q, double g = 0.0) {
        const auto d = catenae::biquad_design<S>::from_spec({r, f0, q, g});
        EXPECT_TRUE(d.has_value()) << static_cast<int>(r) << " at " << f0 << " Q " << q << " " << g << " dB";
        return *d;
    }

    // ---- The kernel ----

    /// A word for the section test, of one of four kinds by `mode`: any, an extreme, a small one,
    /// or any shifted down by a random amount.
    std::int32_t pick32(catenae_test::signal& r, unsigned mode) {
        switch (mode % 4u) {
        case 0:
            return r.next<std::int32_t>();
        case 1:
            return (r.next<std::uint32_t>() & 1u) != 0u ? std::numeric_limits<std::int32_t>::max()
                                                        : std::numeric_limits<std::int32_t>::min() + 1;
        case 2:
            return static_cast<std::int32_t>(r.next<std::uint32_t>() % 2001u) - 1000;
        default:
            return catenae::shift_right(r.next<std::int32_t>(), static_cast<int>(r.next<std::uint32_t>() % 31u));
        }
    }

    /// A 64-bit joint of the same four kinds.
    std::int64_t pick64(catenae_test::signal& r, unsigned mode) {
        const auto hi = static_cast<std::uint64_t>(r.next<std::uint32_t>());
        const auto v  = static_cast<std::int64_t>((hi << 32u) | r.next<std::uint32_t>());
        switch (mode % 4u) {
        case 0:
            return catenae::shift_right(v, 1);
        case 1:
            return (hi & 1u) != 0u ? std::numeric_limits<std::int64_t>::max()
                                   : std::numeric_limits<std::int64_t>::min();
        case 2:
            return static_cast<std::int64_t>(hi % 20001u) - 10000;
        default:
            return catenae::shift_right(v, static_cast<int>(hi % 63u));
        }
    }

    /// The Q31 output's reference: floor((y + 2^(28 - k)) / 2^(29 - k)) exactly, saturated.
    std::int64_t q31_output(std::int64_t y, int k) {
        const wide q = shifted(add(from(y), from(std::int64_t{1} << (28 - k))), static_cast<unsigned>(29 - k), false);
        const bool above = !negative(q) && (q.hi != 0u || low64(q) > std::numeric_limits<std::int32_t>::max());
        const bool below =
            negative(q) && (q.hi != ~std::uint64_t{0} || low64(q) < std::numeric_limits<std::int32_t>::min());
        return above ? std::numeric_limits<std::int32_t>::max()
                     : (below ? std::numeric_limits<std::int32_t>::min() : low64(q));
    }

    /// The Q15 output's reference, in 64 bits.
    std::int64_t q15_output(std::int64_t y, int k) {
        const std::int64_t q = catenae::shift_right(y + (std::int64_t{1} << (13 - k)), 14 - k);
        return q > 32767 ? 32767 : (q < -32768 ? -32768 : q);
    }

    // @relation(CAT-IIR-FIXED-001, scope=function)
    TEST(iir_fixed, EachLadderSectionIsTheExactSumTruncated) {
        catenae_test::signal r(3);
        const auto           p32    = [&r](unsigned mode) { return pick32(r, mode); };
        const auto           p64    = [&r](unsigned mode) { return pick64(r, mode); };
        const std::size_t    trials = k_short ? 20000 : 400000;
        for (std::size_t t = 0; t < trials; ++t) {
            const unsigned              m = r.next<std::uint32_t>();
            std::array<std::int32_t, 5> c{};
            for (std::size_t j = 0; j < 5; ++j) {
                c[j] = p32(m >> (3u + j));
            }
            // The denominator is subtracted: its coefficients are those a stable row can hold.
            c[3] = c[3] == std::numeric_limits<std::int32_t>::min() ? c[3] + 1 : c[3];
            c[4] = c[4] == std::numeric_limits<std::int32_t>::min() ? c[4] + 1 : c[4];
            std::array<std::int64_t, 5> j15{};
            std::array<std::int64_t, 5> j31{};
            for (std::size_t k = 0; k < 5; ++k) {
                j15[k] = p32(m >> k);
                j31[k] = p64(m >> k);
            }
            using q15_ladder         = cd::iir_ladder<std::int16_t>;
            using q31_ladder         = cd::iir_ladder<std::int32_t>;
            const std::int32_t got15 = q15_ladder::section(
                static_cast<std::int32_t>(j15[0]), static_cast<std::int32_t>(j15[1]), static_cast<std::int32_t>(j15[2]),
                static_cast<std::int32_t>(j15[3]), static_cast<std::int32_t>(j15[4]), c[0], c[1], c[2], -c[3], -c[4]);
            ASSERT_EQ(got15, exact_section<std::int32_t>(j15, c)) << t;
            const std::int64_t got31 =
                q31_ladder::section(j31[0], j31[1], j31[2], j31[3], j31[4], c[0], c[1], c[2], -c[3], -c[4]);
            ASSERT_EQ(got31, exact_section<std::int64_t>(j31, c)) << t;
            // The output: the last joint times 2^k, round half up, saturated.
            const int k = static_cast<int>(m % 4u);
            ASSERT_EQ(q31_ladder::output(j31[0], k), q31_output(j31[0], k)) << t;
            ASSERT_EQ(q15_ladder::output(static_cast<std::int32_t>(j15[0]), k), q15_output(j15[0], k)) << t;
        }
    }

    // @relation(CAT-IIR-FIXED-004, scope=function)
    TEST(iir_fixed, EachSaturatingSectionIsTheExactSumTruncatedAndClamped) {
        catenae_test::signal r(4);
        const auto           p32       = [&r](unsigned mode) { return pick32(r, mode); };
        const auto           p64       = [&r](unsigned mode) { return pick64(r, mode); };
        const std::size_t    trials    = k_short ? 20000 : 400000;
        std::size_t          clamped15 = 0;
        std::size_t          clamped31 = 0;
        for (std::size_t t = 0; t < trials; ++t) {
            const unsigned              m = r.next<std::uint32_t>();
            std::array<std::int32_t, 5> c{};
            for (std::size_t j = 0; j < 5; ++j) {
                c[j] = p32(m >> (3u + j));
            }
            c[3] = c[3] == std::numeric_limits<std::int32_t>::min() ? c[3] + 1 : c[3];
            c[4] = c[4] == std::numeric_limits<std::int32_t>::min() ? c[4] + 1 : c[4];
            std::array<std::int64_t, 5> j15{};
            std::array<std::int64_t, 5> j31{};
            for (std::size_t k = 0; k < 5; ++k) {
                j15[k] = p32(m >> k);
                // A saturating cascade's joints reach the whole of int64, its extremes included.
                const auto hi = static_cast<std::uint64_t>(r.next<std::uint32_t>());
                j31[k] = (m >> (8u + k)) % 5u == 0u ? static_cast<std::int64_t>((hi << 32u) | r.next<std::uint32_t>())
                                                    : p64(m >> k);
            }
            using q15_ladder         = cd::iir_ladder<std::int16_t>;
            using q31_ladder         = cd::iir_ladder<std::int32_t>;
            const std::int32_t got15 = q15_ladder::section_saturating(
                static_cast<std::int32_t>(j15[0]), static_cast<std::int32_t>(j15[1]), static_cast<std::int32_t>(j15[2]),
                static_cast<std::int32_t>(j15[3]), static_cast<std::int32_t>(j15[4]), c[0], c[1], c[2], -c[3], -c[4]);
            const std::int32_t want15 = exact_saturating_section<std::int32_t>(j15, c);
            ASSERT_EQ(got15, want15) << t;
            const std::int64_t got31 =
                q31_ladder::section_saturating(j31[0], j31[1], j31[2], j31[3], j31[4], c[0], c[1], c[2], -c[3], -c[4]);
            const std::int64_t want31 = exact_saturating_section<std::int64_t>(j31, c);
            ASSERT_EQ(got31, want31) << t;
            clamped15 +=
                want15 == std::numeric_limits<std::int32_t>::max() || want15 == std::numeric_limits<std::int32_t>::min()
                    ? 1u
                    : 0u;
            clamped31 +=
                want31 == std::numeric_limits<std::int64_t>::max() || want31 == std::numeric_limits<std::int64_t>::min()
                    ? 1u
                    : 0u;
        }
        // Both sides of the word were tried: about half the trials are clamped.
        EXPECT_GT(clamped15, trials / 4);
        EXPECT_LT(clamped15, trials * 3 / 4);
        EXPECT_GT(clamped31, trials / 4);
        EXPECT_LT(clamped31, trials * 3 / 4);
    }

    /// `biquad_fixed_block` against the frame kernel, wrapping or saturating.
    template <typename S, bool Saturate>
    void block_is_frames() {
        using raw                        = catenae::storage_t<S>;
        using joint                      = typename cd::iir_ladder<raw>::joint;
        constexpr std::size_t  ch        = 3;
        const auto             design    = butterworth_at<S, 8>(0.05);
        const auto&            rows      = design.table();
        const int              k         = 2; // any shift: the arithmetic is the same
        constexpr std::size_t  histories = cd::k_fixed_joints<4>;
        const std::size_t      frames    = 4000;
        const std::vector<raw> in        = catenae_test::input_for<catenae::biquad<S, ch, 4>>(frames, 5);
        std::vector<raw>       want(in.size());
        std::vector<joint>     z(ch * histories);
        for (std::size_t f = 0; f < frames; ++f) {
            for (std::size_t c = 0; c < ch; ++c) {
                want[f * ch + c] =
                    cd::biquad_fixed_frame<raw, 4, Saturate>(rows, k, z.data() + c * histories, in[f * ch + c]);
            }
        }
        for (std::uint32_t seed = 1; seed <= 4; ++seed) {
            std::vector<joint>             zb(ch * histories);
            std::vector<raw>               got(in.size());
            const std::vector<std::size_t> parts = catenae_test::splits(frames, 97, seed);
            std::size_t                    at    = 0;
            for (const std::size_t n : parts) {
                cd::biquad_fixed_block<raw, 4, ch, Saturate>(rows, k, zb.data(), in.data() + at * ch, n,
                                                             got.data() + at * ch);
                at += n;
            }
            EXPECT_TRUE(catenae_test::bit_equal(got, want)) << seed;
            EXPECT_TRUE(catenae_test::bit_equal(zb, z)) << seed;
        }
    }

    // @relation(CAT-IIR-FIXED-002, scope=function)
    TYPED_TEST(fixed_formats, TheBlockKernelIsTheFrameKernelFrameAfterFrame) {
        block_is_frames<TypeParam, false>();
        block_is_frames<TypeParam, true>();
    }

    /// Sections of b0 alone, each 1.95 in Q2.30, from a zero state: their joints are x 2^shift
    /// times 1.95 per section, each truncated toward zero, modulo the joint's word.
    template <typename Storage, std::size_t K>
    void wraps_where_its_word_ends(Storage x, double word) {
        using ladder                                   = cd::iir_ladder<Storage>;
        using joint                                    = typename ladder::joint;
        constexpr std::int32_t                      b0 = 2093796557; // 1.95 x 2^30, rounded
        std::array<cd::biquad_row<std::int32_t>, K> rows{};
        for (auto& r : rows) {
            r = {b0, 0, 0, 0, 0};
        }
        std::array<joint, cd::k_fixed_joints<K>> z{};
        const joint                              got = cd::biquad_fixed_joint<Storage, K>(rows, z.data(), x);
        std::array<std::int64_t, 5>              j{};
        j[0]       = ladder::input(x);
        joint want = static_cast<joint>(j[0]);
        for (std::size_t s = 0; s < K; ++s) {
            want = exact_section<joint>(j, {b0, 0, 0, 0, 0});
            j[0] = want;
        }
        EXPECT_EQ(got, want);
        // The true value, 1.95^K full scales, is past the word's range of +-word full scales; the
        // wrapped joint is read modulo 2 word full scales, the sign flipped.
        const double scale = std::ldexp(1.0, ladder::k_joint_frac_bits);
        EXPECT_GT(std::pow(1.95, static_cast<double>(K)), word);
        EXPECT_LT(static_cast<double>(got) / scale, 0.0);
        // The joint before the last is inside the word, past the guard bits; the output saturates it.
        std::array<joint, cd::k_fixed_joints<K - 1>>    z1{};
        std::array<cd::biquad_row<std::int32_t>, K - 1> fewer{};
        for (auto& r : fewer) {
            r = {b0, 0, 0, 0, 0};
        }
        const joint inside = cd::biquad_fixed_joint<Storage, K - 1>(fewer, z1.data(), x);
        EXPECT_GT(static_cast<double>(inside) / scale, 0.999 * std::pow(1.95, static_cast<double>(K - 1)));
        EXPECT_EQ(ladder::output(inside, 0), std::numeric_limits<Storage>::max());
    }

    // @relation(CAT-IIR-FIXED-003, scope=function)
    TEST(iir_fixed, AJointPastItsWordWrapsAndTheOutputAloneSaturates) {
        // Q15's int32 joints wrap past 4 full scales: 1.95^3 = 7.4. Q31's int64 joints hold 8, a
        // biquad having no difference node for the spare bit: 1.95^4 = 14.5.
        wraps_where_its_word_ends<std::int16_t, 3>(32767, 4.0);
        wraps_where_its_word_ends<std::int32_t, 4>(2147483647, 8.0);
    }

    // ---- The stage ----

    // @relation(CAT-BIQUAD-006, scope=function)
    TYPED_TEST(fixed_formats, TheStageRunsTheKernelInAnySplitAndInPlace) {
        using raw                                      = catenae::storage_t<TypeParam>;
        constexpr std::size_t                   ch     = 2;
        const auto                              design = butterworth_at<TypeParam, 4>(0.1);
        const catenae::biquad<TypeParam, ch, 2> stage(design);
        typename decltype(stage)::state         st{};
        catenae::no_workspace                   ws;
        const std::size_t                       frames = 3000;
        const std::vector<raw> in = catenae_test::input_for<catenae::biquad<TypeParam, ch, 2>>(frames, 9);
        std::vector<raw>       out(in.size());
        ASSERT_EQ(stage.run(st, ws, catenae::span<const raw>(in), catenae::span<raw>(out)), frames);
        std::vector<typename cd::iir_ladder<raw>::joint> z(ch * cd::k_fixed_joints<2>);
        for (std::size_t f = 0; f < frames; ++f) {
            for (std::size_t c = 0; c < ch; ++c) {
                const raw want = cd::biquad_fixed_frame<raw, 2>(design.table(), design.gain_shift(),
                                                                z.data() + c * cd::k_fixed_joints<2>, in[f * ch + c]);
                ASSERT_EQ(out[f * ch + c], want) << c << " " << f;
            }
        }
        typename decltype(stage)::state again{};
        std::vector<raw>                buffer = in;
        static_cast<void>(stage.run(again, ws, catenae::span<const raw>(buffer), catenae::span<raw>(buffer)));
        EXPECT_TRUE(catenae_test::bit_equal(buffer, out));
        const catenae::biquad<TypeParam, 2, 1> one(cookbook<TypeParam>(biquad_response::high_shelf, 0.03, 0.7071, 6.0));
        const catenae::butterworth<TypeParam, 3, 8> eighth(butterworth_at<TypeParam, 8>(0.2));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(one));
        EXPECT_TRUE(catenae_test::counts_are_exact(one));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(one, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(one));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(eighth));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(eighth));
    }

    // @relation(CAT-BIQUAD-006, scope=function)
    TEST(biquad_fixed, Q4_27RunsQ31sIntegers) {
        const auto d31 = butterworth_at<catenae::q31, 8>(0.02);
        const auto d27 = butterworth_at<catenae::q4_27, 8>(0.02);
        ASSERT_EQ(std::memcmp(d31.table().data(), d27.table().data(), sizeof(d31.table())), 0);
        EXPECT_EQ(d31.gain_shift(), d27.gain_shift());
        const catenae::butterworth<catenae::q31, 1, 8>   s31(d31);
        const catenae::butterworth<catenae::q4_27, 1, 8> s27(d27);
        decltype(s31)::state                             a{};
        decltype(s27)::state                             b{};
        catenae::no_workspace                            ws;
        const std::vector<std::int32_t> in = catenae_test::input_for<catenae::butterworth<catenae::q31, 1, 8>>(5000, 4);
        std::vector<std::int32_t>       ya(in.size());
        std::vector<std::int32_t>       yb(in.size());
        static_cast<void>(s31.run(a, ws, catenae::span<const std::int32_t>(in), catenae::span<std::int32_t>(ya)));
        static_cast<void>(s27.run(b, ws, catenae::span<const std::int32_t>(in), catenae::span<std::int32_t>(yb)));
        EXPECT_TRUE(catenae_test::bit_equal(ya, yb));
    }

    // @relation(CAT-BIQUAD-007, scope=function)
    TEST(biquad_fixed, Q31FollowsItsModelAtItsOutputsRounding) {
        // The output's rounding alone is 2^-31 / sqrt(12): -196.9 dBFS rms. Measured -197.4 at every
        // order and cutoff from 1e-4 to 0.49 at an eighth of full scale.
        for (const double fc : {1e-4, 1e-3, 0.01, 0.1, 0.45}) {
            EXPECT_LT(floor_db(butterworth_at<catenae::q31, 2>(fc), 0.125, k_frames / 4), -196.0) << fc;
            EXPECT_LT(floor_db(butterworth_at<catenae::q31, 16>(fc), 0.125, k_frames / 4), -196.0) << fc;
        }
        EXPECT_LT(floor_db(cookbook<catenae::q31>(biquad_response::peaking, 0.01, 8.0, 9.0), 0.125, k_frames / 4),
                  -190.0);
        EXPECT_LT(floor_db(cookbook<catenae::q31>(biquad_response::high_shelf, 0.02, 0.7071, 9.0), 0.125, k_frames / 4),
                  -190.0);
    }

    // @relation(CAT-BIQUAD-007, scope=function)
    TEST(biquad_fixed, Q15sFloorByOrderAndCutoffIsTheCards) {
        // At half scale over 200,000 frames (20,000 under an emulator), each floor against the
        // bound the requirement states; the run prints what it measured. On a host, over the
        // battery's 200,000 frames, each is also the figure the requirement gives it, to its tenth.
        const std::size_t n      = k_frames;
        const auto        report = [](const char* what, double db, double bound, double quoted) {
            std::printf("[ measured ] q15 %s: %.3f dBFS, the bound %.1f\n", what, db, bound);
            EXPECT_LT(db, bound) << what;
#if !defined(CATENAE_TEST_EMULATED)
            EXPECT_NEAR(db, quoted, 0.05) << what;
#else
            static_cast<void>(quoted);
#endif
        };
        report("order 2 at 0.01", floor_db(butterworth_at<catenae::q15, 2>(0.01), 0.5, n), -100.5, -101.1);
        report("order 16 at 0.01", floor_db(butterworth_at<catenae::q15, 16>(0.01), 0.5, n), -100.0, -100.7);
        report("order 2 at 2e-3", floor_db(butterworth_at<catenae::q15, 2>(2e-3), 0.5, n), -99.5, -100.1);
        report("order 16 at 2e-3", floor_db(butterworth_at<catenae::q15, 16>(2e-3), 0.5, n), -82.5, -83.8);
        report("order 2 at 1e-3", floor_db(butterworth_at<catenae::q15, 2>(1e-3), 0.5, n), -93.0, -93.6);
        report("order 16 at 1e-3", floor_db(butterworth_at<catenae::q15, 16>(1e-3), 0.5, n), -71.0, -71.2);
    }

    /// S's stage of `design` driven 5,000 frames by half-scale noise or a full-scale square, then
    /// its exact tail of zeros: whether its next output is zero, and whether its joints are.
    template <typename S, std::size_t K>
    std::pair<bool, bool> drains(const catenae::biquad_design<S, K>& design, std::uint32_t seed, bool square) {
        using raw = catenae::storage_t<S>;
        const catenae::biquad<S, 1, K>           stage(design);
        typename catenae::biquad<S, 1, K>::state st{};
        catenae::no_workspace                    ws;
        catenae_test::signal                     noise(seed);
        const raw                                top    = std::numeric_limits<raw>::max();
        const std::size_t                        period = 2 + seed % 97;
        for (std::size_t i = 0; i < 5000; ++i) {
            const raw x = square ? (i % period < period / 2 ? top : static_cast<raw>(-top))
                                 : static_cast<raw>(noise.next<raw>() / 2);
            raw       y = 0;
            static_cast<void>(stage.run(st, ws, catenae::span<const raw>(&x, 1), catenae::span<raw>(&y, 1)));
        }
        const raw zero = 0;
        raw       y    = 0;
        for (std::size_t i = 0; i < design.tail_frames(); ++i) {
            static_cast<void>(stage.run(st, ws, catenae::span<const raw>(&zero, 1), catenae::span<raw>(&y, 1)));
        }
        bool joints = true;
        for (const auto v : st.z) {
            joints = joints && v == 0;
        }
        static_cast<void>(stage.run(st, ws, catenae::span<const raw>(&zero, 1), catenae::span<raw>(&y, 1)));
        return {y == 0, joints};
    }

    // @relation(CAT-BIQUAD-008, CAT-STAGE-019, scope=function)
    TYPED_TEST(fixed_formats, AfterItsExactTailTheOutputIsZero) {
        const double low = catenae::min_frequency<TypeParam>;
        for (const double f : {low, 0.01, 0.1, 0.45}) {
            for (std::uint32_t seed = 1; seed <= (k_short ? 1u : 3u); ++seed) {
                for (const bool square : {false, true}) {
                    const auto b2  = drains(butterworth_at<TypeParam, 2>(f), seed, square);
                    const auto b16 = drains(butterworth_at<TypeParam, 16>(f), seed, square);
                    EXPECT_TRUE(b2.first && b2.second) << f << " " << seed;
                    EXPECT_TRUE(b16.first && b16.second) << f << " " << seed;
                    for (const double q : {0.7071, 10.0}) {
                        const auto p = drains(cookbook<TypeParam>(biquad_response::peaking, f < 0.4 ? f : 0.4, q, -6.0),
                                              seed, square);
                        EXPECT_TRUE(p.first && p.second) << f << " " << q;
                    }
                }
            }
        }
    }

    // @relation(CAT-BIQUAD-008, CAT-BIQUAD-014, scope=function)
    TEST(biquad_fixed, ALimitCycleInTheJointsIsSilent) {
        // A +11 dB peak of Q 40 at 0.03 in q31, from the start below, holds a zero-input limit cycle
        // in its joints: at most 201 LSB of a Q2.60 joint, 61 bits below the output's LSB, so its
        // output is zero after the tail.
        const auto                              d = cookbook<catenae::q31>(biquad_response::peaking, 0.03, 40.0, 11.0);
        const catenae::biquad<catenae::q31, 1>  stage(d);
        catenae::biquad<catenae::q31, 1>::state st{};
        catenae::no_workspace                   ws;
        // The start: 20,000 frames of half-scale noise from std::mt19937 of seed 5, a generator the
        // standard defines, found by a search over seeds that is not part of the battery.
        std::mt19937 rng(5);
        for (std::size_t i = 0; i < 20000; ++i) {
            const auto   x = static_cast<std::int32_t>(static_cast<double>(static_cast<std::int32_t>(rng()))
                                                       / 2147483648.0 * 2147483647.0 * 0.5);
            std::int32_t y = 0;
            static_cast<void>(
                stage.run(st, ws, catenae::span<const std::int32_t>(&x, 1), catenae::span<std::int32_t>(&y, 1)));
        }
        const std::int32_t zero   = 0;
        std::int32_t       y      = 0;
        std::int64_t       peak   = 0;
        bool               silent = true;
        for (std::size_t i = 0; i < d.tail_frames() + 50000; ++i) {
            static_cast<void>(
                stage.run(st, ws, catenae::span<const std::int32_t>(&zero, 1), catenae::span<std::int32_t>(&y, 1)));
            if (i >= d.tail_frames()) {
                silent = silent && y == 0;
                for (const std::int64_t v : st.z) {
                    peak = std::max(peak, v < 0 ? -v : v);
                }
            }
        }
        EXPECT_TRUE(silent);
        // The cycle, pinned at the requirement's 201 LSB: a change that drains it or moves it is a
        // change to the kernel.
        EXPECT_EQ(peak, 201);
    }

    // A q15 peak of +6 dB and Q 500 at 0.005, its pole so close to the circle that the cycle in its
    // joints, about 1 / (1 - a2) of their LSBs, reaches the output's: from 3,000 frames of a square
    // of period 252 at plus and minus 32,767 it holds 1 and 2 LSB after its exact tail of
    // 1,113,089 frames, where its residue is 0.
    // @relation(CAT-BIQUAD-016, scope=function)
    TEST(biquad_fixed, ASectionCloseToTheCircleCyclesAtQ15sOutput) {
        const auto                              d = cookbook<catenae::q15>(biquad_response::peaking, 0.005, 500.0, 6.0);
        const catenae::biquad<catenae::q15, 1>  stage(d);
        catenae::biquad<catenae::q15, 1>::state st{};
        catenae::no_workspace                   ws;
        EXPECT_EQ(stage.flush_residue(), 0.0f);
        ASSERT_EQ(stage.tail_frames(), 1113089u);
        std::vector<std::int16_t> in(3000);
        for (std::size_t n = 0; n < in.size(); ++n) {
            in[n] = static_cast<std::int16_t>((n % 252) < 126 ? 32767 : -32767);
        }
        std::vector<std::int16_t> out(in.size());
        static_cast<void>(stage.run(st, ws, catenae::span<const std::int16_t>(in), catenae::span<std::int16_t>(out)));
        // The tail runs through one buffer of zeros at a time: 1.1 million frames would not fit the
        // emulated boards' heap whole.
        const std::size_t               total = stage.tail_frames() + 20000;
        const std::vector<std::int16_t> zeros(4096, 0);
        std::vector<std::int16_t>       tail(zeros.size());
        std::size_t                     moving = 0;
        int                             peak   = 0;
        for (std::size_t done = 0; done < total; done += zeros.size()) {
            const std::size_t count = std::min(zeros.size(), total - done);
            static_cast<void>(stage.run(st, ws, catenae::span<const std::int16_t>(zeros.data(), count),
                                        catenae::span<std::int16_t>(tail.data(), count)));
            for (std::size_t n = done < stage.tail_frames() ? stage.tail_frames() - done : 0; n < count; ++n) {
                moving += tail[n] != 0 ? 1u : 0u;
                peak = std::max(peak, tail[n] < 0 ? -tail[n] : static_cast<int>(tail[n]));
            }
        }
        EXPECT_EQ(moving, 16566u); // the cycle, pinned: a change that drains it is a change to the kernel
        EXPECT_EQ(peak, 2);
    }

    /// Whether S's stage keeps every joint below 4 full scales for a full-scale sine at the peak of
    /// a +12 dB section, and what it does with the input that drives a resonance's output to its
    /// impulse response's L1 norm, 4.17 full scales: q15's word, 4, wraps; q31's, 8, holds it.
    template <typename S>
    void sine_inside_worst_input_wraps() {
        using raw                   = catenae::storage_t<S>;
        using joint                 = typename cd::iir_ladder<raw>::joint;
        const double          scale = std::ldexp(1.0, cd::iir_ladder<raw>::k_joint_frac_bits);
        const raw             top   = std::numeric_limits<raw>::max();
        catenae::no_workspace ws;
        {
            const auto                               d = cookbook<S>(biquad_response::peaking, 0.05, 1.0, 12.0);
            const catenae::biquad<S, 1, 1>           stage(d);
            typename catenae::biquad<S, 1, 1>::state st{};
            double                                   largest = 0.0;
            for (std::size_t i = 0; i < 4000; ++i) {
                const auto x = static_cast<raw>(std::lround(
                    static_cast<double>(top) * std::sin(2.0 * 3.141592653589793 * 0.05 * static_cast<double>(i))));
                raw        y = 0;
                static_cast<void>(stage.run(st, ws, catenae::span<const raw>(&x, 1), catenae::span<raw>(&y, 1)));
                for (const joint v : st.z) {
                    largest = std::max(largest, std::fabs(static_cast<double>(v)) / scale);
                }
            }
            EXPECT_LT(largest, 4.0);
            EXPECT_GT(largest, 3.9); // the peak gain, 3.98, reached
        }
        // A +11 dB peak of Q 40 at 0.03: its impulse response's L1 norm is 4.17.
        const auto               d = cookbook<S>(biquad_response::peaking, 0.03, 40.0, 11.0);
        model<1>                 m(d);
        const std::size_t        n = 3000;
        std::vector<long double> h(n);
        for (std::size_t i = 0; i < n; ++i) {
            h[i] = m.step(i == 0 ? 1.0L : 0.0L);
        }
        long double l1 = 0;
        for (const long double v : h) {
            l1 += std::fabs(v);
        }
        EXPECT_NEAR(static_cast<double>(l1), 4.17, 0.01);
        const catenae::biquad<S, 1, 1>           stage(d);
        typename catenae::biquad<S, 1, 1>::state st{};
        model<1>                                 exact(d);
        long double                              want = 0;
        for (std::size_t i = 0; i < n; ++i) {
            const raw x = h[n - 1 - i] < 0 ? static_cast<raw>(-top) : top; // matched to h, reversed
            raw       y = 0;
            static_cast<void>(stage.run(st, ws, catenae::span<const raw>(&x, 1), catenae::span<raw>(&y, 1)));
            want = exact.step(static_cast<long double>(x) / static_cast<long double>(full_scale<S>()));
        }
        // The last joint against the true value: in q15 it is far from it, wrapped; in q31 it is
        // the value, and only the output saturates.
        const double got   = static_cast<double>(st.z[1]) / scale;
        const double truth = static_cast<double>(want) / std::ldexp(1.0, d.gain_shift());
        EXPECT_GT(truth, 4.1);
        if (std::is_same<S, catenae::q15>::value) {
            EXPECT_GT(std::fabs(got - truth), 1.0);
        }
        else {
            EXPECT_NEAR(got, truth, 1e-6);
        }
    }

    // @relation(CAT-BIQUAD-009, CAT-BIQUAD-013, scope=function)
    TEST(biquad_fixed, AFullScaleSineStaysInsideAndTheWorstInputWraps) {
        sine_inside_worst_input_wraps<catenae::q15>();
        sine_inside_worst_input_wraps<catenae::q31>();
    }

    /// A full-scale square wave at the resonance of a low-pass of Q 3.9 at 0.05 of the rate, the
    /// audit's case: how many of 4,000 output frames have the sign opposite the exact design's
    /// where that is past full scale, and the largest the exact last joint is, in full scales.
    template <typename S, catenae::biquad_overflow Overflow = catenae::biquad_overflow::unchecked>
    std::pair<std::size_t, double> square_at_the_resonance() {
        using raw                                              = catenae::storage_t<S>;
        const auto                                         d   = cookbook<S>(biquad_response::lowpass, 0.05, 3.9, 0.0);
        const raw                                          top = std::numeric_limits<raw>::max();
        const catenae::biquad<S, 1, 1, Overflow>           stage(d);
        typename catenae::biquad<S, 1, 1, Overflow>::state st{};
        catenae::no_workspace                              ws;
        model<1>                                           exact(d);
        std::size_t                                        opposite = 0;
        double                                             largest  = 0.0;
        for (std::size_t i = 0; i < 4000; ++i) {
            const raw x = i % 20 < 10 ? top : static_cast<raw>(-top); // 20 frames a period: 0.05
            raw       y = 0;
            static_cast<void>(stage.run(st, ws, catenae::span<const raw>(&x, 1), catenae::span<raw>(&y, 1)));
            const auto want = static_cast<double>(
                exact.step(static_cast<long double>(x) / static_cast<long double>(full_scale<S>())));
            largest = std::max(largest, std::fabs(want) / std::ldexp(1.0, d.gain_shift()));
            if (std::fabs(want) > 1.0 && (want < 0.0) != (y < 0)) {
                ++opposite;
            }
        }
        return {opposite, largest};
    }

    // The audit of 2026-12-01, finding 6: the scaling keeps a sine inside, and a square wave's
    // fundamental is 4 / pi of its level. At a resonance of Q 3.9 the last joint is asked for 4.96
    // full scales, past q15's 4 and within q31's 8, and q15's output is of the wrong sign for a
    // fifth of the frames. The card states it; this pins it.
    // @relation(CAT-BIQUAD-010, scope=function)
    TEST(biquad_fixed, AFullScaleSquareWaveAtAResonanceWrapsQ15) {
        const auto q15 = square_at_the_resonance<catenae::q15>();
        const auto q31 = square_at_the_resonance<catenae::q31>();
        std::printf("a full-scale square at a low-pass's resonance, Q 3.9 at 0.05: the last joint asked for %.2f "
                    "full scales; %u of 4000 frames of the wrong sign in q15, %u in q31\n",
                    q15.second, static_cast<unsigned>(q15.first), static_cast<unsigned>(q31.first));
        // The requirement's figures: 4.96 full scales asked for, to its hundredth, and 725 frames of
        // 4,000 of the wrong sign, unchecked; saturating, none (SaturatingTheOverloadsKeepsTheirSign).
        EXPECT_NEAR(q15.second, 4.96, 0.005);
        EXPECT_EQ(q15.first, 725u);
        EXPECT_EQ(q31.first, 0u);
    }

    /// What a full-scale sine at 0.05 of the rate, switched on from rest at a phase of 16 degrees,
    /// does to a +12 dB peak of Q 0.2 there: the largest the exact last joint is in the first 100
    /// frames and in the last 4,000 of 20,000, in full scales, and how many of those last frames
    /// the output has the sign opposite the exact design's where that is past half a full scale.
    struct onset {
        double      first;
        double      steady;
        std::size_t opposite;
        double      error; ///< the largest |output - design| over those frames, in full scales
    };

    template <typename S, catenae::biquad_overflow Overflow = catenae::biquad_overflow::unchecked>
    onset sine_switched_on() {
        using raw                                              = catenae::storage_t<S>;
        const auto                                         d   = cookbook<S>(biquad_response::peaking, 0.05, 0.2, 12.0);
        const raw                                          top = std::numeric_limits<raw>::max();
        const catenae::biquad<S, 1, 1, Overflow>           stage(d);
        typename catenae::biquad<S, 1, 1, Overflow>::state st{};
        catenae::no_workspace                              ws;
        model<1>                                           exact(d);
        onset                                              o{0.0, 0.0, 0, 0.0};
        const std::size_t                                  n     = 20000;
        const double                                       phase = 16.0 * 3.141592653589793 / 180.0;
        for (std::size_t i = 0; i < n; ++i) {
            const auto x = static_cast<raw>(std::lround(
                static_cast<double>(top) * std::sin(2.0 * 3.141592653589793 * 0.05 * static_cast<double>(i) + phase)));
            raw        y = 0;
            static_cast<void>(stage.run(st, ws, catenae::span<const raw>(&x, 1), catenae::span<raw>(&y, 1)));
            const double want =
                static_cast<double>(exact.step(static_cast<long double>(x) / static_cast<long double>(full_scale<S>())))
                / std::ldexp(1.0, d.gain_shift());
            if (i < 100) {
                o.first = std::max(o.first, std::fabs(want));
            }
            if (i >= n - 4000) {
                o.steady = std::max(o.steady, std::fabs(want));
                if (std::fabs(want) > 0.5 && (want < 0.0) != (y < 0)) {
                    ++o.opposite;
                }
                const double design = std::ldexp(want, d.gain_shift());
                const double clip   = design > 1.0 ? 1.0 : (design < -1.0 ? -1.0 : design);
                o.error             = std::max(o.error, std::fabs(static_cast<double>(y) / full_scale<S>() - clip));
            }
        }
        return o;
    }

    // A sine is inside in the steady state (CAT-BIQUAD-009), but switched on from rest it overshoots
    // that state: at a low Q near the designer's +12.04 dB the onset asks q15's last joint for more
    // than its 4 full scales, and q15 does not come back from the wrap. q31's joint holds it.
    // @relation(CAT-BIQUAD-009, CAT-BIQUAD-017, scope=function)
    TEST(biquad_fixed, ASineSwitchedOnAtALowQWrapsQ15) {
        const onset q15 = sine_switched_on<catenae::q15>();
        const onset q31 = sine_switched_on<catenae::q31>();
        std::printf(
            "a full-scale sine switched on at a +12 dB peak of Q 0.2: the last joint asked for %.4f full scales "
            "at the onset, %.4f in the steady state; %u of the last 4000 frames of the wrong sign in q15, "
            "%u in q31\n",
            q15.first, q15.steady, static_cast<unsigned>(q15.opposite), static_cast<unsigned>(q31.opposite));
        EXPECT_GT(q15.first, 4.0);
        EXPECT_LT(q15.steady, 4.0);
        EXPECT_GE(q15.opposite, 300u); // 400 on the host: input rounding moves it a little
        EXPECT_EQ(q31.opposite, 0u);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figures, on a host: 4.167 and 3.979 full scales, to the last digit, and
        // 400 of the last 4,000 frames of the wrong sign.
        EXPECT_NEAR(q15.first, 4.167, 0.0005);
        EXPECT_NEAR(q15.steady, 3.979, 0.0005);
        EXPECT_EQ(q15.opposite, 400u);
#endif
    }

    // Saturating, the three overloads keep their sign: the square at the resonance and the
    // switched-on sine clip in q15 where they wrapped, and the sine comes back to the design.
    // @relation(CAT-BIQUAD-010, CAT-BIQUAD-017, scope=function)
    TEST(biquad_fixed, SaturatingTheOverloadsKeepsTheirSign) {
        constexpr auto sat    = catenae::biquad_overflow::saturates;
        const auto     square = square_at_the_resonance<catenae::q15, sat>();
        const onset    on15   = sine_switched_on<catenae::q15, sat>();
        const onset    on31   = sine_switched_on<catenae::q31, sat>();
        std::printf("[ measured ] saturating: the square at the resonance %u of 4000 frames of the wrong sign; the "
                    "sine switched on %u of the last 4000, within %.2e of the design in q15 and %.2e in q31\n",
                    static_cast<unsigned>(square.first), static_cast<unsigned>(on15.opposite), on15.error, on31.error);
        EXPECT_EQ(square.first, 0u);
        EXPECT_EQ(on15.opposite, 0u);
        EXPECT_EQ(on31.opposite, 0u);
        EXPECT_LT(on15.error, 1e-4);
        EXPECT_LT(on31.error, 1e-8);
#if !defined(CATENAE_TEST_EMULATED)
        // The figures the requirement gives as measured, on a host, to their last digit.
        EXPECT_NEAR(on15.error, 3.05e-5, 0.005e-5);
        EXPECT_NEAR(on31.error, 4.66e-10, 0.005e-10);
#endif
        // Unchecked, the q15 sine does not come back.
        EXPECT_GT(sine_switched_on<catenae::q15>().error, 0.5);
    }

    /// The matched input of CAT-BIQUAD-013 through a stage of either arithmetic: its last joint, in
    /// full scales, and the exact design's, in full scales of the joint.
    template <typename S, catenae::biquad_overflow Overflow>
    std::pair<double, double> matched_input_joint() {
        using raw                      = catenae::storage_t<S>;
        const double             scale = std::ldexp(1.0, cd::iir_ladder<raw>::k_joint_frac_bits);
        const raw                top   = std::numeric_limits<raw>::max();
        const auto               d     = cookbook<S>(biquad_response::peaking, 0.03, 40.0, 11.0);
        model<1>                 m(d);
        const std::size_t        n = 3000;
        std::vector<long double> h(n);
        for (std::size_t i = 0; i < n; ++i) {
            h[i] = m.step(i == 0 ? 1.0L : 0.0L);
        }
        const catenae::biquad<S, 1, 1, Overflow>           stage(d);
        typename catenae::biquad<S, 1, 1, Overflow>::state st{};
        catenae::no_workspace                              ws;
        model<1>                                           exact(d);
        long double                                        want = 0;
        for (std::size_t i = 0; i < n; ++i) {
            const raw x = h[n - 1 - i] < 0 ? static_cast<raw>(-top) : top;
            raw       y = 0;
            static_cast<void>(stage.run(st, ws, catenae::span<const raw>(&x, 1), catenae::span<raw>(&y, 1)));
            want = exact.step(static_cast<long double>(x) / static_cast<long double>(full_scale<S>()));
        }
        return {static_cast<double>(st.z[1]) / scale, static_cast<double>(want) / std::ldexp(1.0, d.gain_shift())};
    }

    // Saturating, the matched input's last joint keeps its sign: q15's, clamped on the way, ends at
    // 3.94 full scales where 4.17 are asked for, inside its word; q31's word holds it, as unchecked.
    // @relation(CAT-BIQUAD-013, scope=function)
    TEST(biquad_fixed, SaturatingTheMatchedInputKeepsTheJointsSign) {
        constexpr auto sat = catenae::biquad_overflow::saturates;
        const auto     q15 = matched_input_joint<catenae::q15, sat>();
        const auto     q31 = matched_input_joint<catenae::q31, sat>();
        std::printf("[ measured ] saturating, the matched input's last joint: q15 %.6f full scales for %.4f; q31 "
                    "%.6f for %.4f\n",
                    q15.first, q15.second, q31.first, q31.second);
        // The requirement's figures, to their hundredth: q15's joint ends at 3.94 full scales and
        // q31's reaches the 4.17 asked for.
        EXPECT_GT(q15.second, 4.1);
        EXPECT_NEAR(q15.first, 3.94, 0.005);
        EXPECT_NEAR(q31.first, q31.second, 1e-6);
        EXPECT_NEAR(q31.first, 4.17, 0.005);
    }

    /// A stage of `a` under a full-scale sine at `f`, given `b` at frame 4,000: the largest
    /// |output - b's stage run alone| over the last 2,000 of 24,000 frames, in full scales.
    template <typename S, catenae::biquad_overflow Overflow>
    double redesigned_under_a_sine(const catenae::biquad_design<S>& a, const catenae::biquad_design<S>& b, double f) {
        using raw = catenae::storage_t<S>;
        catenae::biquad<S, 1, 1, Overflow>                 stage(a);
        const catenae::biquad<S, 1, 1, Overflow>           alone(b);
        typename catenae::biquad<S, 1, 1, Overflow>::state st{};
        typename catenae::biquad<S, 1, 1, Overflow>::state ref{};
        catenae::no_workspace                              ws;
        const double                                       top   = static_cast<double>(std::numeric_limits<raw>::max());
        const std::size_t                                  total = 24000;
        double                                             off   = 0.0;
        for (std::size_t i = 0; i < total; ++i) {
            if (i == 4000) {
                stage.set_design(b);
            }
            const auto x =
                static_cast<raw>(std::lround(top * std::sin(2.0 * 3.141592653589793 * f * static_cast<double>(i))));
            raw y = 0;
            raw r = 0;
            static_cast<void>(stage.run(st, ws, catenae::span<const raw>(&x, 1), catenae::span<raw>(&y, 1)));
            static_cast<void>(alone.run(ref, ws, catenae::span<const raw>(&x, 1), catenae::span<raw>(&r, 1)));
            if (i >= total - 2000) {
                off = std::max(off, std::fabs(static_cast<double>(y) - static_cast<double>(r)) / full_scale<S>());
            }
        }
        return off;
    }

    /// The three redesigns of CAT-BIQUAD-020 in S: unchecked and saturating, how far each is from
    /// the new design 18,000 frames on.
    template <typename S>
    std::array<double, 6> three_redesigns() {
        using overflow               = catenae::biquad_overflow;
        const auto            high   = cookbook<S>(biquad_response::highpass, 0.3, 3.0);
        const auto            low    = cookbook<S>(biquad_response::lowpass, 0.002, 0.7);
        const auto            low_q3 = cookbook<S>(biquad_response::lowpass, 0.05, 3.0);
        const auto            peak   = cookbook<S>(biquad_response::peaking, 0.01, 4.0, 11.0);
        const auto            cut    = cookbook<S>(biquad_response::peaking, 0.2, 4.0, -12.0);
        std::array<double, 6> r{};
        r[0] = redesigned_under_a_sine<S, overflow::unchecked>(high, low, 0.3);
        r[1] = redesigned_under_a_sine<S, overflow::saturates>(high, low, 0.3);
        r[2] = redesigned_under_a_sine<S, overflow::unchecked>(low_q3, peak, 0.25);
        r[3] = redesigned_under_a_sine<S, overflow::saturates>(low_q3, peak, 0.25);
        r[4] = redesigned_under_a_sine<S, overflow::unchecked>(cut, peak, 0.15);
        r[5] = redesigned_under_a_sine<S, overflow::saturates>(cut, peak, 0.15);
        std::printf("[ measured ] %s, 18,000 frames after a redesign under a full-scale sine, full scales from the "
                    "new design: a high-pass at 0.3 to a low-pass at 0.002, %.3f unchecked and %.3f saturating; a "
                    "low-pass at 0.05 to a +11 dB peak at 0.01, %.3f and %.3f; a -12 dB peak at 0.2 to the same, "
                    "%.3f and %.3f\n",
                    catenae::format_traits<S>::is_fixed_point && sizeof(catenae::storage_t<S>) == 2 ? "q15" : "q31",
                    r[0], r[1], r[2], r[3], r[4], r[5]);
        return r;
    }

    // @relation(CAT-BIQUAD-020, scope=function)
    TEST(biquad_fixed, ARedesignUnderALiveSignalCanLeaveTheOutputWrong) {
        const auto q15 = three_redesigns<catenae::q15>();
        const auto q31 = three_redesigns<catenae::q31>();
        // Unchecked, a wrapped low-pass holds its rail, a full scale away as the requirement says;
        // saturating, it comes back to the design.
        EXPECT_GT(q15[0], 0.9);
        EXPECT_LT(q15[0], 1.5);
        EXPECT_GT(q31[0], 0.9);
        EXPECT_LT(q31[0], 1.5);
        EXPECT_LT(q15[1], 1e-3);
        EXPECT_LT(q31[1], 1e-6);
        // Either way, the peak holds the sine inverted, two full scales from the design.
        for (const double away : {q15[2], q15[3], q31[2], q31[3]}) {
            EXPECT_GT(away, 1.9);
            EXPECT_LT(away, 2.5);
        }
        // And in q15 a redesign that unchecked comes back from, saturating does not: two full
        // scales away.
        EXPECT_LT(q15[4], 1e-3);
        EXPECT_GT(q15[5], 1.9);
        EXPECT_LT(q15[5], 2.5);
    }

    /// S's two arithmetics over `design` driven by half-scale noise: whether their outputs and
    /// states are the same bits.
    template <typename S, std::size_t K>
    bool same_bits_inside(const catenae::biquad_design<S, K>& design, std::uint32_t seed) {
        using raw = catenae::storage_t<S>;
        const catenae::biquad<S, 1, K>                                      a(design);
        const catenae::biquad<S, 1, K, catenae::biquad_overflow::saturates> b(design);
        typename decltype(a)::state                                         sa{};
        typename decltype(b)::state                                         sb{};
        catenae::no_workspace                                               ws;
        catenae_test::signal                                                noise(seed);
        std::vector<raw>                                                    in(k_short ? 4000 : 20000);
        for (auto& x : in) {
            x = static_cast<raw>(noise.next<raw>() / 2);
        }
        std::vector<raw> ya(in.size());
        std::vector<raw> yb(in.size());
        static_cast<void>(a.run(sa, ws, catenae::span<const raw>(in), catenae::span<raw>(ya)));
        static_cast<void>(b.run(sb, ws, catenae::span<const raw>(in), catenae::span<raw>(yb)));
        return catenae_test::bit_equal(ya, yb) && sa.z == sb.z;
    }

    // @relation(CAT-BIQUAD-018, scope=function)
    TYPED_TEST(fixed_formats, SaturatingIsUncheckedWhereNoJointLeavesItsWord) {
        const double  low  = catenae::min_frequency<TypeParam>;
        std::uint32_t seed = 1;
        for (const double f : {low, 0.01, 0.1, 0.45}) {
            EXPECT_TRUE(same_bits_inside(butterworth_at<TypeParam, 4>(f), ++seed)) << f;
            EXPECT_TRUE(same_bits_inside(butterworth_at<TypeParam, 16>(f), ++seed)) << f;
            for (const double q : {0.7071, 8.0}) {
                for (const double g : {-12.0, 9.0}) {
                    EXPECT_TRUE(same_bits_inside(cookbook<TypeParam>(biquad_response::peaking, f < 0.4 ? f : 0.4, q, g),
                                                 ++seed))
                        << f << " " << q << " " << g;
                }
            }
        }
    }

    // ---- The design ----

    /// |the cascade of rows 0 to i| at f, the rows in Q2.30 and the last scaled by 2^k when i is
    /// the last.
    template <std::size_t K>
    double partial_gain(const std::array<cd::biquad_row<std::int32_t>, K>& rows, std::size_t i, double f, int k) {
        const std::complex<double> zi  = std::polar(1.0, -2.0 * 3.141592653589793 * f);
        const std::complex<double> zi2 = zi * zi;
        std::complex<double>       r   = 1.0;
        for (std::size_t s = 0; s <= i; ++s) {
            std::array<double, 5> c{};
            for (std::size_t j = 0; j < 5; ++j) {
                c[j] = static_cast<double>(rows[s][j]) / 1073741824.0;
            }
            r *= (c[0] + c[1] * zi + c[2] * zi2) / (1.0 + c[3] * zi + c[4] * zi2);
        }
        return std::abs(r) * (i + 1 == K ? std::ldexp(1.0, k) : 1.0);
    }

    /// The largest |partial i| over a dense grid on [0, 1/2], refined about its best point.
    template <std::size_t K>
    double dense_peak(const std::array<cd::biquad_row<std::int32_t>, K>& rows, std::size_t i, int k) {
        const std::size_t n    = k_short ? 1u << 14u : 1u << 18u;
        double            best = 0.0;
        double            at   = 0.0;
        for (std::size_t g = 0; g <= n; ++g) {
            const double f = 0.5 * static_cast<double>(g) / static_cast<double>(n);
            const double v = partial_gain(rows, i, f, k);
            if (v > best) {
                best = v;
                at   = f;
            }
        }
        for (double step = 0.5 / static_cast<double>(n); step > 1e-15; step /= 2.0) {
            for (const double f : {at - step, at + step}) {
                if (f >= 0.0 && f <= 0.5 && partial_gain(rows, i, f, k) > best) {
                    best = partial_gain(rows, i, f, k);
                    at   = f;
                }
            }
        }
        return best;
    }

    // @relation(CAT-BIQUAD-DESIGN-006, scope=function)
    TYPED_TEST(fixed_formats, EveryInnerJointPeaksAtOneAndTheLastAtTheDesigns) {
        // The rounded design's peaks are the scaling's within its coefficients' rounding: the
        // card's response bound at the minimum frequency, 0.05 dB, and 1e-6 above 0.005.
        const auto check = [](const auto& d, double peak, double tol, const char* what) {
            using design_t          = std::decay_t<decltype(d)>;
            constexpr std::size_t k = design_t::sections;
            for (std::size_t i = 0; i + 1 < k; ++i) {
                EXPECT_NEAR(dense_peak(d.table(), i, 0), 1.0, tol) << what << " joint " << i + 1;
            }
            EXPECT_NEAR(dense_peak(d.table(), k - 1, d.gain_shift()), peak, tol * peak) << what;
        };
        // Under an emulator, the list's two ends.
        const double                low     = catenae::min_frequency<TypeParam>;
        const std::array<double, 4> cutoffs = {low, 0.45, 0.01, 0.2};
        for (std::size_t c = 0; c < (k_short ? 2u : cutoffs.size()); ++c) {
            const double fc  = cutoffs[c];
            const double tol = fc > 0.005 ? 1e-6 : 6e-3;
            check(butterworth_at<TypeParam, 8>(fc), 1.0, tol, "order 8");
            check(butterworth_at<TypeParam, 16>(fc), 1.0, tol, "order 16");
        }
        check(cookbook<TypeParam>(biquad_response::peaking, 0.05, 1.0, 12.0), std::pow(10.0, 12.0 / 20.0), 1e-6,
              "+12 dB");
        check(cookbook<TypeParam>(biquad_response::bandpass_skirt, 0.1, 3.0), 3.0, 1e-6, "skirt of Q 3");
    }

    // @relation(CAT-BIQUAD-DESIGN-006, scope=function)
    TYPED_TEST(fixed_formats, TheRoundedDesignIsTheDoubleDesignWithinTheCardsBound) {
        // At the minimum frequency the worst passband departure, measured: 0.0060 dB at order 2 and
        // 0.0448 at order 16 at 1e-4 (q31, Q4.27); under 0.00001 and 0.00039 at 1e-3 (q15).
        const auto worst = [](const auto& fixed, const auto& exact, double fc) {
            using design_t            = std::decay_t<decltype(fixed)>;
            constexpr std::size_t k   = design_t::sections;
            double                dev = 0.0;
            for (int g = 0; g <= 1024; ++g) {
                const double               f  = fc * g / 1024.0;
                const std::complex<double> zi = std::polar(1.0, -2.0 * 3.141592653589793 * f);
                std::complex<double>       r  = 1.0;
                for (std::size_t s = 0; s < k; ++s) {
                    const auto& c = exact.table()[s];
                    r *= (c[0] + c[1] * zi + c[2] * zi * zi) / (1.0 + c[3] * zi + c[4] * zi * zi);
                }
                dev =
                    std::max(dev, std::fabs(20.0 * std::log10(partial_gain(fixed.table(), k - 1, f, fixed.gain_shift()))
                                            - 20.0 * std::log10(std::abs(r))));
            }
            return dev;
        };
        const double low     = catenae::min_frequency<TypeParam>;
        const bool   q15     = std::is_same<TypeParam, catenae::q15>::value;
        const double two     = worst(butterworth_at<TypeParam, 2>(low), butterworth_at<double, 2>(low), low);
        const double sixteen = worst(butterworth_at<TypeParam, 16>(low), butterworth_at<double, 16>(low), low);
        std::printf("[ measured ] the rounded design at %g: %.5f dB at order 2, %.5f at order 16\n", low, two, sixteen);
        EXPECT_LT(two, q15 ? 3e-4 : 0.007);
        EXPECT_LT(sixteen, q15 ? 5e-4 : 0.05);
#if !defined(CATENAE_TEST_EMULATED)
        // In q31 and Q4.27 the requirement's two figures, to their last digit, on a host.
        if (!q15) {
            EXPECT_NEAR(two, 0.0060, 0.00005);
            EXPECT_NEAR(sixteen, 0.0448, 0.00005);
        }
#endif
    }

    /// S's stage of `design` driven by 0.9 of full scale, constant or alternating in sign, for
    /// three of its exact tails and 2,000 frames: the last output.
    template <typename S, std::size_t K>
    catenae::storage_t<S> settles_to(const catenae::biquad_design<S, K>& design, bool alternating) {
        using raw = catenae::storage_t<S>;
        const catenae::biquad<S, 1, K>           stage(design);
        typename catenae::biquad<S, 1, K>::state st{};
        catenae::no_workspace                    ws;
        const raw                                level = static_cast<raw>(std::lround(0.9 * full_scale<S>()));
        const std::size_t                        n     = 3 * design.tail_frames() + 2000;
        raw                                      y     = 0;
        for (std::size_t i = 0; i < n; ++i) {
            const raw x = alternating && i % 2 != 0 ? static_cast<raw>(-level) : level;
            static_cast<void>(stage.run(st, ws, catenae::span<const raw>(&x, 1), catenae::span<raw>(&y, 1)));
        }
        return y;
    }

    /// Whether every section's numerator sums to 0 in integers, b1's sign turned for Nyquist.
    template <typename Design>
    bool numerators_sum_to_zero(const Design& design, bool at_nyquist) {
        bool all = true;
        for (const auto& row : design.table()) {
            const std::int64_t b1 = at_nyquist ? -std::int64_t{row[1]} : std::int64_t{row[1]};
            all                   = all && std::int64_t{row[0]} + b1 + std::int64_t{row[2]} == 0;
        }
        return all;
    }

    // The audit of 2026-12-01, finding 2: three roundings left a high-pass's numerator summing to
    // an LSB of Q2.30, so 0.9 of full scale of DC came out of a 20 Hz high-pass in q31 77 dB down
    // and stayed.
    // @relation(CAT-BIQUAD-DESIGN-010, scope=function)
    TYPED_TEST(fixed_formats, ANumeratorsZeroAtDcOrNyquistIsExact) {
        const double low = catenae::min_frequency<TypeParam>;
        for (const double f :
             k_short ? std::vector<double>{0.01} : std::vector<double>{low, 20.0 / 48000.0, 0.01, 0.2}) {
            if (f < low) {
                continue; // 20 Hz at 48 kHz is below q15's lowest
            }
            for (const double q : {0.7071, 3.0}) {
                const auto high = cookbook<TypeParam>(biquad_response::highpass, f, q);
                EXPECT_TRUE(numerators_sum_to_zero(high, false)) << f << " Q " << q;
                EXPECT_EQ(settles_to(high, false), 0) << "a high-pass, DC in: " << f << " Q " << q;
                const auto skirt = cookbook<TypeParam>(biquad_response::bandpass_skirt, f, q);
                const auto peak  = cookbook<TypeParam>(biquad_response::bandpass_peak, f, q);
                EXPECT_TRUE(numerators_sum_to_zero(skirt, false) && numerators_sum_to_zero(skirt, true)) << f;
                EXPECT_TRUE(numerators_sum_to_zero(peak, false) && numerators_sum_to_zero(peak, true)) << f;
                EXPECT_EQ(settles_to(peak, false), 0) << "a band-pass, DC in: " << f << " Q " << q;
                EXPECT_EQ(settles_to(peak, true), 0) << "a band-pass, Nyquist in: " << f << " Q " << q;
                const auto lowpass = cookbook<TypeParam>(biquad_response::lowpass, f, q);
                EXPECT_TRUE(numerators_sum_to_zero(lowpass, true)) << f << " Q " << q;
                EXPECT_EQ(settles_to(lowpass, true), 0) << "a low-pass, Nyquist in: " << f << " Q " << q;
            }
            const auto b2 = butterworth_at<TypeParam, 2>(f);
            const auto b8 = butterworth_at<TypeParam, 8>(f);
            EXPECT_TRUE(numerators_sum_to_zero(b2, true) && numerators_sum_to_zero(b8, true)) << f;
            EXPECT_EQ(settles_to(b2, true), 0) << "order 2, Nyquist in: " << f;
            EXPECT_EQ(settles_to(b8, true), 0) << "order 8, Nyquist in: " << f;
        }
        // A numerator with no such zero is the three roundings, as it was.
        const auto notch = cookbook<TypeParam>(biquad_response::notch, 0.01, 0.7071);
        EXPECT_FALSE(numerators_sum_to_zero(notch, false) || numerators_sum_to_zero(notch, true));
    }

    // @relation(CAT-BIQUAD-DESIGN-007, scope=function)
    TYPED_TEST(fixed_formats, MakeRefusesAGainOf4AndChoosesTheLeastShift) {
        using design = catenae::biquad_design<TypeParam>;
        EXPECT_TRUE(design::from_spec({biquad_response::peaking, 0.05, 1.0, 12.0}).has_value());
        EXPECT_EQ(design::from_spec({biquad_response::peaking, 0.05, 1.0, 12.05}).error(),
                  catenae::status::out_of_range);
        // A skirt's peak gain is its Q: refused from 4, either side of the edge.
        EXPECT_TRUE(design::from_spec({biquad_response::bandpass_skirt, 0.1, 3.99, 0.0}).has_value());
        EXPECT_EQ(design::from_spec({biquad_response::bandpass_skirt, 0.1, 4.01, 0.0}).error(),
                  catenae::status::out_of_range);
        // The high shelf's b1 passes -2 long before its gain nears the limit: its shift takes it.
        EXPECT_EQ(cookbook<TypeParam>(biquad_response::high_shelf, 0.03, 0.7071, 1.0).gain_shift(), 0);
        EXPECT_EQ(cookbook<TypeParam>(biquad_response::high_shelf, 0.03, 0.7071, 3.0).gain_shift(), 1);
        EXPECT_EQ(cookbook<TypeParam>(biquad_response::high_shelf, 0.01, 0.7071, 12.0).gain_shift(), 2);
        EXPECT_EQ(cookbook<TypeParam>(biquad_response::low_shelf, 0.01, 0.7071, 12.0).gain_shift(), 0);
        EXPECT_EQ((butterworth_at<TypeParam, 16>(0.1).gain_shift()), 0);
        // The frequency bounds are the format's.
        const double low = catenae::min_frequency<TypeParam>;
        EXPECT_EQ(
            (catenae::butterworth_design<TypeParam, 4>::from_spec(catenae::butterworth_spec{low * 0.999}).error()),
            catenae::status::out_of_range);
        EXPECT_EQ((catenae::butterworth_design<TypeParam, 4>::from_spec(catenae::butterworth_spec{0.5 - low * 0.999})
                       .error()),
                  catenae::status::out_of_range);
        EXPECT_TRUE((catenae::butterworth_design<TypeParam, 4>::from_spec(catenae::butterworth_spec{low}).has_value()));
    }

    /// The largest |partial i| of double rows on a dense grid over [0, 1/2], refined by halving
    /// steps about its best point, through the complex evaluation the search does not use.
    double dense_partial_peak(catenae::span<const cd::biquad_row<double>> exact, std::size_t i) {
        const auto mag = [&exact, i](double f) {
            const std::complex<double> zi = std::polar(1.0, -2.0 * 3.141592653589793 * f);
            std::complex<double>       r  = 1.0;
            for (std::size_t s = 0; s <= i; ++s) {
                const auto& c = exact[s];
                r *= (c[0] + c[1] * zi + c[2] * zi * zi) / (1.0 + c[3] * zi + c[4] * zi * zi);
            }
            return std::abs(r);
        };
        const std::size_t n    = k_short ? 1u << 14u : 1u << 20u;
        double            best = 0.0;
        double            at   = 0.0;
        for (std::size_t g = 0; g <= n; ++g) {
            const double f = 0.5 * static_cast<double>(g) / static_cast<double>(n);
            const double v = mag(f);
            best           = v > best ? v : best;
            at             = v >= best ? f : at;
        }
        for (double step = 0.5 / static_cast<double>(n); step > 1e-16; step /= 2.0) {
            for (const double f : {at - step, at + step}) {
                const double v = f >= 0.0 && f <= 0.5 ? mag(f) : 0.0;
                at             = v > best ? f : at;
                best           = v > best ? v : best;
            }
        }
        return best;
    }

    /// The search's peaks of each partial cascade of `exact` against the dense search's: |H| near
    /// DC with poles near z = 1 is evaluated to about 2e-9 in double (measured 1.8e-9 at 1e-4,
    /// order 16), so agreement is held to 1e-8, and the search's never below it by more.
    template <std::size_t K>
    void search_finds_the_peaks(const std::array<cd::biquad_row<double>, K>& exact, std::array<double, 8>& peaks,
                                const char* what) {
        cd::cascade_partial_peaks(catenae::span<const cd::biquad_row<double>>(exact.data(), K),
                                  catenae::span<double>(peaks.data(), K));
        for (std::size_t i = 0; i < K; ++i) {
            const double best = dense_partial_peak(catenae::span<const cd::biquad_row<double>>(exact.data(), K), i);
            EXPECT_NEAR(peaks[i], best, 1e-8 * best) << what << " partial " << i;
            EXPECT_GE(peaks[i], best * (1.0 - 1e-8)) << what << " partial " << i;
        }
    }

    // @relation(CAT-BIQUAD-DESIGN-008, scope=function)
    TEST(biquad_fixed, ThePeakSearchFindsTheDenseSearchsPeak) {
        std::array<double, 8> peaks{};
        const auto            check = [&peaks](const auto& exact, const char* what) {
            search_finds_the_peaks(exact, peaks, what);
        };
        // Under an emulator, the list's two ends.
        std::array<cd::biquad_row<double>, 8> bw{};
        const std::array<double, 5>           cutoffs = {1e-4, 0.4999, 1e-3, 0.03, 0.3};
        for (std::size_t c = 0; c < (k_short ? 2u : cutoffs.size()); ++c) {
            const double fc = cutoffs[c];
            cd::butterworth_sections(16, fc, catenae::butterworth_response::lowpass,
                                     catenae::span<cd::biquad_row<double>>(bw));
            check(bw, "order 16");
            // Scaled, every inner partial peaks at 1 and the whole at the design's peak, in double.
            std::array<cd::biquad_row<double>, 8> scaled = bw;
            const double                          whole = cd::linf_scale(catenae::span<cd::biquad_row<double>>(scaled));
            check(scaled, "order 16, scaled");
            for (std::size_t i = 0; i + 1 < 8; ++i) {
                EXPECT_NEAR(peaks[i], 1.0, 1e-12) << fc << " joint " << i + 1;
            }
            EXPECT_NEAR(peaks[7], whole, 1e-12 * whole) << fc;
            EXPECT_NEAR(whole, 1.0, 1e-8) << fc; // a Butterworth's peak is its unity at DC
        }
        // A resonance far narrower than the uniform scan's step: Q 200 at 1e-3.
        const auto narrow = cd::cookbook_section({biquad_response::peaking, 1e-3, 200.0, 9.0}, 1e-5);
        ASSERT_TRUE(narrow.has_value());
        const std::array<cd::biquad_row<double>, 1> one = {{*narrow}};
        check(one, "Q 200");
    }

    // @relation(CAT-BIQUAD-DESIGN-009, scope=function)
    TYPED_TEST(fixed_formats, FromTableTakesAShiftOf0To3) {
        using design                               = catenae::biquad_design<TypeParam, 1>;
        constexpr std::int32_t                one  = 1073741824;
        constexpr typename design::table_type rows = {{{one / 8, one / 4, one / 8, -one / 2, one / 4}}};
        constexpr design                      d    = design::from_table(rows, {1.0f, 0.5f, 100, 50, 0.0f}, 3);
        static_assert(d.gain_shift() == 3, "the shift is the table's");
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design::from_table(rows, {1.0f, 0.5f, 100, 50, 0.0f}, 4)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(catenae::biquad_design<float>::from_table(
                                 {{{0.25f, 0.5f, 0.25f, -0.5f, 0.25f}}}, {1.0f, 0.5f, 100, 50, 0.0f}, 1)));
    }

    // @relation(CAT-BIQUAD-DESIGN-009, scope=function)
    TEST(biquad_fixed, TheExampleTablesAreWhatMakeGives) {
        // Within an LSB a coefficient where another libm rounds the double design otherwise; the
        // numbers and the shift exactly.
        const auto check = [](const auto& table, const auto& made) {
            for (std::size_t s = 0; s < 2; ++s) {
                for (std::size_t j = 0; j < 5; ++j) {
                    EXPECT_LE(std::abs(static_cast<long long>(table.table()[s][j]) - made.table()[s][j]), 1) << s << j;
                }
            }
            EXPECT_EQ(table.gain_shift(), made.gain_shift());
            EXPECT_EQ(table.tail_frames(), made.tail_frames());
            EXPECT_EQ(table.practical_tail_frames(), made.practical_tail_frames());
            EXPECT_EQ(table.flush_residue(), made.flush_residue());
            EXPECT_NEAR(table.latency().nominal, made.latency().nominal, 1e-5f);
            EXPECT_NEAR(table.latency().deviation, made.latency().deviation, 1e-5f);
        };
        check(example::lowpass_at_0_1_q31, butterworth_at<catenae::q31, 4>(0.1));
        check(example::lowpass_at_0_1_q15, butterworth_at<catenae::q15, 4>(0.1));
    }

    // @relation(CAT-BIQUAD-DESIGN-007, scope=function)
    TEST(biquad_fixed, TheFixedPointExampleTablesAreWhatMakeGives) {
        // examples/fixed_point.h: the 20 Hz high-pass at 48 kHz, its float row within a float ulp
        // and its q31 row within an LSB where another libm rounds the double design otherwise.
        const catenae::biquad_spec spec{biquad_response::highpass, 20.0 / 48000.0, 0.7071067811865476, 0.0};
        const auto                 f = catenae::biquad_design<float, 1>::from_spec(spec);
        const auto                 q = catenae::biquad_design<catenae::q31, 1>::from_spec(spec);
        ASSERT_TRUE(f.has_value() && q.has_value());
        for (std::size_t j = 0; j < 5; ++j) {
            const float t = example::rumble.table()[0][j];
            const float m = f->table()[0][j];
            EXPECT_LE(std::fabs(double(t) - double(m)), std::fabs(double(std::nextafter(t, m)) - double(t))) << j;
            EXPECT_LE(std::abs(static_cast<long long>(example::rumble_q31.table()[0][j]) - q->table()[0][j]), 1) << j;
        }
        EXPECT_EQ(example::rumble_q31.gain_shift(), q->gain_shift());
        for (const auto* pair : {&example::rumble.numbers(), &example::rumble_q31.numbers()}) {
            const auto& made = pair == &example::rumble.numbers() ? f->numbers() : q->numbers();
            EXPECT_NEAR(static_cast<double>(pair->tail_frames), static_cast<double>(made.tail_frames), 1.0);
            EXPECT_NEAR(static_cast<double>(pair->practical_tail_frames),
                        static_cast<double>(made.practical_tail_frames), 1.0);
            // The float row's bound, and none in q31; the bound is made of the row it holds.
            EXPECT_NEAR(pair->flush_residue, made.flush_residue, 1e-6f * made.flush_residue);
            EXPECT_NEAR(pair->nominal_latency, made.nominal_latency, 1e-5f);
            EXPECT_NEAR(pair->latency_deviation, made.latency_deviation, 1e-3f);
        }
        // In q15 the same spec is below its lowest frequency.
        const auto h = catenae::biquad_design<catenae::q15, 1>::from_spec(spec);
        ASSERT_FALSE(h.has_value());
        EXPECT_EQ(h.error(), catenae::status::out_of_range);
    }

} // namespace
