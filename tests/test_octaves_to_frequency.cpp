/// @file test_octaves_to_frequency.cpp
/// @brief `octaves_to_frequency` (include/catenae/octaves_to_frequency.h) and the log domain's
/// `exp2_q31` (include/catenae/log_domain.h): 2^o against its exact value in each format,
/// its ends, its order, and the stage's contract.
//
// Copyright 2026 Timothy Place
//
// On a hosted leg the sweeps read every word of Q7.24's top octave and every 3rd of the 34 below
// Nyquist, and every 3rd float from -18 octaves; under an emulator they stride, as the log
// domain's do (test_log_domain.cpp), a point costing a call into the maths library in double.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/detail/control_tables.h"
#include "catenae/detail/log_domain_tables.h"
#include "catenae/log_domain.h"
#include "catenae/octaves_to_frequency.h"
#include "catenae_test/harness.h"

namespace {

    namespace cd = catenae::detail;
    using catenae::octaves_to_frequency;
    using catenae::q7_24;

#if defined(CATENAE_TEST_EMULATED)
    constexpr std::int64_t  k_word_stride  = 40961; ///< a prime, so the low bits vary
    constexpr std::int64_t  k_top_stride   = 13;
    constexpr std::uint32_t k_float_stride = 100003;
    constexpr std::uint32_t k_near_stride  = 1000003;
    constexpr int           k_doubles      = 20000;
#else
    constexpr std::int64_t  k_word_stride  = 3;
    constexpr std::int64_t  k_top_stride   = 1;
    constexpr std::uint32_t k_float_stride = 3;
    constexpr std::uint32_t k_near_stride  = 61;
    constexpr int           k_doubles      = 1000000;
#endif

    constexpr std::int32_t k_one   = 1 << 24; ///< an octave in Q7.24
    constexpr std::int32_t k_max31 = std::numeric_limits<std::int32_t>::max();

    float float_of(std::uint32_t bits) {
        float v;
        std::memcpy(&v, &bits, sizeof v);
        return v;
    }

    std::uint32_t bits_of(float v) {
        std::uint32_t bits;
        std::memcpy(&bits, &v, sizeof bits);
        return bits;
    }

    std::uint64_t bits_of(double v) {
        std::uint64_t bits;
        std::memcpy(&bits, &v, sizeof bits);
        return bits;
    }

    double double_of(std::uint64_t bits) {
        double v;
        std::memcpy(&v, &bits, sizeof v);
        return v;
    }

    // --- A reference for double: 2^o in double-double -------------------------------------------
    // long double is double on MSVC and on the Arm legs, so 2^o is computed here as an unevaluated
    // sum hi + lo (Dekker, "A floating-point technique for extending the available precision",
    // Numer. Math. 18, 1971): o - floor(o) exactly, times ln 2 in two parts, and exp by its series,
    // each step about 2^-100 of its value, so the stage's error is read to far below 2^-53.

    struct dd {
        double hi;
        double lo;
    };

    dd two_sum(double a, double b) {
        const double s  = a + b;
        const double bb = s - a;
        return {s, (a - (s - bb)) + (b - bb)};
    }

    dd quick_two_sum(double a, double b) {
        const double s = a + b;
        return {s, b - (s - a)};
    }

    /// a times b exactly, by Veltkamp's split: the battery is built with contraction off.
    dd two_prod(double a, double b) {
        constexpr double split = 134217729.0; // 2^27 + 1
        const double     p     = a * b;
        const double     ta    = split * a;
        const double     ah    = ta - (ta - a);
        const double     al    = a - ah;
        const double     tb    = split * b;
        const double     bh    = tb - (tb - b);
        const double     bl    = b - bh;
        return {p, ((ah * bh - p) + ah * bl + al * bh) + al * bl};
    }

    dd add(dd a, dd b) {
        const dd s = two_sum(a.hi, b.hi);
        return quick_two_sum(s.hi, s.lo + a.lo + b.lo);
    }

    dd mul(dd a, dd b) {
        const dd p = two_prod(a.hi, b.hi);
        return quick_two_sum(p.hi, p.lo + a.hi * b.lo + a.lo * b.hi);
    }

    dd div_small(dd a, double k) {
        const double q  = a.hi / k;
        const dd     qk = two_prod(q, k);
        return quick_two_sum(q, ((a.hi - qk.hi) - qk.lo + a.lo) / k);
    }

    /// 2^o for o in [-1022, 1], as hi + lo.
    dd exp2_reference(double o) {
        constexpr dd ln2{0.6931471805599453, 2.3190468138462996e-17};
        const double n = std::floor(o);
        const dd     f = two_sum(o, -n); // exactly o - n, in [0, 1)
        const dd     t = mul(f, ln2);
        dd           sum{1.0, 0.0};
        dd           term{1.0, 0.0};
        for (int k = 1; k <= 30; ++k) {
            term = div_small(mul(term, t), static_cast<double>(k));
            sum  = add(sum, term);
        }
        const double scale = std::ldexp(1.0, static_cast<int>(n));
        return {sum.hi * scale, sum.lo * scale};
    }

    /// |got - 2^o| / 2^o, in units of 2^-53.
    double double_error(double o, double got) {
        const dd exact = exp2_reference(o);
        return std::fabs((got - exact.hi) - exact.lo) / exact.hi * 9007199254740992.0;
    }


    // @relation(CAT-LOG-DOMAIN-004, CAT-OCTAVES-001, CAT-OCTAVES-005, scope=function)
    TEST(octaves_to_frequency, Q7_24IsTwoToTheOInQ31) {
        // The words the battery reads across the 34 octaves below Nyquist, and every word of the
        // top octave, each against 2^o x 2^31 and the word above it.
        double      worst = 0.0;
        std::size_t falls = 0;
        for (std::int64_t o = -1; o >= -34LL * k_one; o -= (o >= -k_one ? k_top_stride : k_word_stride)) {
            const auto         e     = static_cast<std::int32_t>(o);
            const std::int32_t got   = catenae::exp2_q31(e);
            const double       exact = std::exp2(static_cast<double>(e) / 16777216.0) * 2147483648.0;
            worst                    = std::max(worst, std::fabs(static_cast<double>(got) - exact));
            falls += got > catenae::exp2_q31(e + 1) ? 1u : 0u;
        }
        EXPECT_LE(worst, 16.0) << "within 16 of q31's last bit";
        EXPECT_EQ(falls, 0u) << "it never falls as o rises";
        // The stage is the function.
        for (const std::int32_t o :
             std::array<std::int32_t, 4>{{-1, -k_one, -3 * k_one - 5000000, -12 * k_one - 12345}}) {
            EXPECT_EQ(octaves_to_frequency<q7_24>::value(o), catenae::exp2_q31(o));
        }
    }


    // @relation(CAT-LOG-DOMAIN-004, CAT-OCTAVES-001, scope=function)
    TEST(octaves_to_frequency, Q7_24HasItsEnds) {
        EXPECT_EQ(catenae::exp2_q31(0), k_max31) << "Nyquist is not a word: one step below it";
        EXPECT_EQ(catenae::exp2_q31(1), k_max31);
        EXPECT_EQ(catenae::exp2_q31(k_max31), k_max31);
        EXPECT_EQ(catenae::exp2_q31(-1), 2147483546) << "one word below 0";
        EXPECT_EQ(catenae::exp2_q31(-k_one), 1073741824) << "a quarter of the rate, exactly";
        EXPECT_EQ(catenae::exp2_q31(-31 * k_one), 1) << "q31's one step";
        EXPECT_EQ(catenae::exp2_q31(-32 * k_one), 1) << "half a step, rounded up";
        EXPECT_EQ(catenae::exp2_q31(-32 * k_one - 1), 0);
        EXPECT_EQ(catenae::exp2_q31(-33 * k_one), 0);
        EXPECT_EQ(catenae::exp2_q31(std::numeric_limits<std::int32_t>::min()), 0);
        for (int n = 0; n <= 30; ++n) {
            EXPECT_EQ(catenae::exp2_q31(-(n + 1) * k_one), std::int32_t{1} << (30 - n)) << "a whole octave is exact";
        }
    }


    // @relation(CAT-OCTAVES-002, CAT-OCTAVES-005, scope=function)
    TEST(octaves_to_frequency, FloatIsTwoToTheOWithinTwoOfItsLastBit) {
        // Negative floats: a larger pattern is a larger magnitude, so a lower o.
        double      worst = 0.0;
        std::size_t falls = 0;
        for (std::uint32_t i = bits_of(-0x1.0p-30f); i <= bits_of(-18.0f); i += k_float_stride) {
            const float o   = float_of(i);
            const float got = octaves_to_frequency<float>::value(o);
            worst = std::max(worst, std::fabs(static_cast<double>(got) / std::exp2(static_cast<double>(o)) - 1.0));
            falls += got > octaves_to_frequency<float>::value(float_of(i - 1u)) ? 1u : 0u;
        }
        EXPECT_LE(worst * 16777216.0, 2.0) << "within 2 of 2^-24 of 2^o";
        EXPECT_EQ(falls, 0u) << "it never falls as o rises";
        // From -2^-30 up to the largest below 0: at most 1, and never falling.
        float last = octaves_to_frequency<float>::value(-0x1.0p-30f);
        for (std::uint32_t i = bits_of(-0x1.0p-30f); i > 0x80000000u; i -= std::min(k_near_stride, i - 0x80000000u)) {
            const float got = octaves_to_frequency<float>::value(float_of(i));
            EXPECT_LE(got, 1.0f);
            EXPECT_GE(got, last);
            last = got;
        }
    }


    // @relation(CAT-CONTROL-TABLES-001, scope=function)
    TEST(control_tables, TheDoubleQuotientIsTwoToTheFWithinItsBound) {
        // 1 + f r(f) summed in double-double from the coefficients as written, so that what is
        // read is the table's error and not the stage's roundings, at the generator's 4001 points.
        const auto& r     = cd::k_exp2_quotient_f64;
        double      worst = 0.0;
        for (int i = 0; i <= 4000; ++i) {
            const double f   = static_cast<double>(i) / 4000.0;
            dd           acc = {r[r.size() - 1], 0.0};
            for (std::size_t k = r.size() - 1; k-- > 0;) {
                acc = add(mul(acc, dd{f, 0.0}), dd{r[k], 0.0});
            }
            const dd got   = add(mul(acc, dd{f, 0.0}), dd{1.0, 0.0});
            const dd exact = exp2_reference(f); // f in [0, 1]: its floor is 0 or 1, f less it exact
            const dd diff  = add(got, dd{-exact.hi, -exact.lo});
            worst          = std::max(worst, std::fabs(diff.hi) / exact.hi * 9007199254740992.0);
        }
        std::printf("[ measured ] control_tables: 1 + f r(f) within %.4f of 2^-53\n", worst);
        EXPECT_LE(worst, 0.28) << "within 0.28 of 2^-53, as the generator measured it";
    }


    /// R(u) at u = i / 4000, tan(pi sqrt(u) / 2)(1 - u) / sqrt(u) with its ends, in long double:
    /// within about 1e-12 of itself near u = 1, where the tangent's argument is rounded close to its
    /// pole, which is far below what the float and Q2.30 tables are held to.
    long double tan_quotient_reference(int i) {
        const long double pi = 3.141592653589793238462643383279502884L;
        if (i == 0) {
            return pi / 2.0L;
        }
        if (i == 4000) {
            return 4.0L / pi;
        }
        const long double u = static_cast<long double>(i) / 4000.0L;
        const long double x = std::sqrt(u);
        return std::tan(pi * x / 2.0L) * (1.0L - u) / x;
    }


    /// R of a table at u, by Horner in double-double.
    template <typename T, std::size_t N>
    dd tan_quotient_dd(const std::array<T, N>& r, dd u, double scale) {
        dd acc = {static_cast<double>(r[N - 1]) * scale, 0.0};
        for (std::size_t k = N - 1; k-- > 0;) {
            acc = add(mul(acc, u), dd{static_cast<double>(r[k]) * scale, 0.0});
        }
        return acc;
    }


    /// a / b in double-double, by one correction of the quotient of the high parts.
    dd divide(dd a, dd b) {
        const double q = a.hi / b.hi;
        const dd     r = add(a, mul(dd{-q, 0.0}, b));
        return add(dd{q, 0.0}, dd{r.hi / b.hi, 0.0});
    }


    // @relation(CAT-CONTROL-TABLES-002, scope=function)
    TEST(control_tables, TheTangentQuotientsAreRWithinTheirBounds) {
        // The float and Q2.30 tables at the generator's 4001 points against R in long double.
        double worst_f32 = 0.0;
        double worst_q30 = 0.0;
        for (int i = 0; i <= 4000; ++i) {
            const double      u     = static_cast<double>(i) / 4000.0;
            const long double exact = tan_quotient_reference(i);
            const dd          f32   = tan_quotient_dd(cd::k_tan_quotient_f32, dd{u, 0.0}, 1.0);
            const dd          q30   = tan_quotient_dd(cd::k_tan_quotient_q30, dd{u, 0.0}, 1.0 / 1073741824.0);
            worst_f32 =
                std::max(worst_f32, static_cast<double>(std::fabs(static_cast<long double>(f32.hi) / exact - 1.0L)));
            worst_q30 =
                std::max(worst_q30, static_cast<double>(std::fabs(static_cast<long double>(q30.hi) / exact - 1.0L)));
        }
        // The double table where R is known in closed form, every step in double-double: R(0) =
        // pi / 2, R(1/9) = 8 sqrt(3) / 9, R(1/4) = 3 / 2, R(4/9) = 5 sqrt(3) / 6 and R(1) = 4 / pi.
        constexpr dd pi{3.141592653589793, 1.2246467991473532e-16};
        const double root  = std::sqrt(3.0);
        const dd     sqrt3 = add(dd{root, 0.0}, dd{(3.0 - root * root - two_prod(root, root).lo) / (2.0 * root), 0.0});
        const std::array<std::pair<dd, dd>, 5> points    = {{
            {dd{0.0, 0.0}, div_small(pi, 2.0)},
            {div_small(dd{1.0, 0.0}, 9.0), div_small(mul(dd{8.0, 0.0}, sqrt3), 9.0)},
            {dd{0.25, 0.0}, dd{1.5, 0.0}},
            {div_small(dd{4.0, 0.0}, 9.0), div_small(mul(dd{5.0, 0.0}, sqrt3), 6.0)},
            {dd{1.0, 0.0}, divide(dd{4.0, 0.0}, pi)},
        }};
        double                                 worst_f64 = 0.0;
        for (const auto& [u, exact] : points) {
            const dd got  = tan_quotient_dd(cd::k_tan_quotient_f64, u, 1.0);
            const dd diff = add(got, dd{-exact.hi, -exact.lo});
            worst_f64     = std::max(worst_f64, std::fabs(diff.hi) / exact.hi);
        }
        std::printf("[ measured ] control_tables: R within %.3g in float, %.3g in Q2.30, %.3g in double at "
                    "five points\n",
                    worst_f32, worst_q30, worst_f64);
        EXPECT_LE(worst_f32, 4.3e-8) << "the float table, as the generator measured it";
        EXPECT_LE(worst_q30, 2.1e-9) << "the Q2.30 table, as the generator measured it";
        EXPECT_LE(worst_f64, 4.1e-17) << "the double table, as the generator measured it";
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figure for the Q2.30 table on a host, to its last digit.
        EXPECT_NEAR(worst_q30, 2.1e-9, 0.05e-9);
#endif
    }


    // @relation(CAT-OCTAVES-003, CAT-OCTAVES-005, scope=function)
    TEST(octaves_to_frequency, DoubleIsTwoToTheOWithinTwoOfItsLastBit) {
        std::mt19937_64                        g(53);
        std::uniform_real_distribution<double> octaves(-18.0, 0.0);
        double                                 worst = 0.0;
        std::size_t                            falls = 0;
        for (int k = 0; k < k_doubles; ++k) {
            const double o = octaves(g);
            if (!(o < 0.0)) {
                continue;
            }
            const double got = octaves_to_frequency<double>::value(o);
            worst            = std::max(worst, double_error(o, got));
            // The double above o: a smaller magnitude, so a smaller pattern.
            falls += got > octaves_to_frequency<double>::value(double_of(bits_of(o) - 1u)) ? 1u : 0u;
        }
        EXPECT_LE(worst, 2.0) << "within 2 of 2^-53 of 2^o";
        EXPECT_EQ(falls, 0u) << "it never falls as o rises";
        // What the requirement compares the quotient with: the log domain's, of degree 5, read in
        // double by Horner as 1 + f r(f) at the 4001 points i / 4000 of [0, 1], is 5.7e-09 of 2^f.
        const auto& r5 = cd::k_exp2_quotient;
        double      q5 = 0.0;
        for (int i = 0; i <= 4000; ++i) {
            const double f   = static_cast<double>(i) / 4000.0;
            double       acc = static_cast<double>(r5[r5.size() - 1]) / 1073741824.0;
            for (std::size_t k = r5.size() - 1; k-- > 0;) {
                acc = acc * f + static_cast<double>(r5[k]) / 1073741824.0;
            }
            const dd exact = exp2_reference(f);
            q5             = std::max(q5, std::fabs(((1.0 + f * acc) - exact.hi) - exact.lo) / exact.hi);
        }
        std::printf("[ measured ] the log domain's quotient of degree 5 in double: within %.4g of 2^f\n", q5);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figure on a host, to its last digit.
        EXPECT_NEAR(q5, 5.7e-9, 0.05e-9);
#endif
        // The reference itself, where 2^o is a power of two.
        EXPECT_EQ(exp2_reference(-3.0).hi, 0.125);
        EXPECT_EQ(exp2_reference(-3.0).lo, 0.0);
    }


    /// Whether `x` has the bits of `y`.
    template <typename T>
    bool same_bits(T x, T y) {
        return std::memcmp(&x, &y, sizeof x) == 0;
    }

    template <typename T>
    void expect_the_ends(T lowest_exponent) {
        using stage   = octaves_to_frequency<T>;
        using limits  = std::numeric_limits<T>;
        const T q_nan = limits::quiet_NaN();
        const T s_nan = limits::signaling_NaN();
        const T m_nan = -limits::quiet_NaN();
        EXPECT_TRUE(same_bits(stage::value(q_nan), q_nan)) << "not a number gives it back";
        EXPECT_TRUE(same_bits(stage::value(s_nan), s_nan));
        EXPECT_TRUE(same_bits(stage::value(m_nan), m_nan));
        for (const T o : {limits::infinity(), T{0}, -T{0}, T{1}, T{1e6}, limits::max()}) {
            EXPECT_EQ(stage::value(o), T{1}) << "Nyquist, exactly";
        }
        const T below_zero = -limits::denorm_min();
        EXPECT_EQ(stage::value(below_zero), T{1}) << "the largest below 0";
        EXPECT_EQ(stage::value(T{-1}), T{0.5}) << "a quarter of the rate, exactly";
        EXPECT_EQ(stage::value(lowest_exponent), limits::min()) << "the smallest normal number";
        EXPECT_EQ(stage::value(std::nextafter(lowest_exponent, -limits::infinity())), T{0}) << "no subnormal";
        EXPECT_EQ(stage::value(lowest_exponent - T{1}), T{0});
        EXPECT_EQ(stage::value(-limits::max()), T{0});
        EXPECT_EQ(stage::value(-limits::infinity()), T{0});
    }


    // @relation(CAT-OCTAVES-004, scope=function)
    TEST(octaves_to_frequency, FloatAndDoubleHaveTheirEnds) {
        expect_the_ends<float>(-126.0f);
        expect_the_ends<double>(-1022.0);
    }


    // @relation(CAT-OCTAVES-005, scope=function)
    TEST(octaves_to_frequency, IsAStageOfNoMemory) {
        constexpr octaves_to_frequency<float>  in_float{};
        constexpr octaves_to_frequency<double> in_double{};
        constexpr octaves_to_frequency<q7_24>  in_q7_24{};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(in_float));
        EXPECT_TRUE(catenae_test::counts_are_exact(in_float));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(in_float, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(in_float));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(in_double));
        EXPECT_TRUE(catenae_test::counts_are_exact(in_double));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(in_q7_24));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(in_q7_24));
        EXPECT_TRUE(catenae_test::counts_are_exact(in_q7_24));
        using fixed_stage = octaves_to_frequency<q7_24>;
        static_assert(std::is_same<catenae::stage_traits<fixed_stage>::input_port,
                                   catenae::control_port<q7_24, catenae::unit::octaves>>::value,
                      "octaves in Q7.24");
        static_assert(std::is_same<catenae::stage_traits<fixed_stage>::output_port,
                                   catenae::control_port<catenae::q31, catenae::unit::frequency>>::value,
                      "a frequency in q31");
        static_assert(!catenae::stage_traits<fixed_stage>::is_in_place, "two ports, never in place");
        static_assert(!catenae::stage_traits<octaves_to_frequency<float>>::is_in_place, "two units");
        // Other formats do not compile: tests/compile_fail/octaves_to_frequency_format.cpp.
        // A run writes each frame's value.
        fixed_stage::state              st{};
        fixed_stage::workspace          ws{};
        const std::vector<std::int32_t> in = {0, -k_one, -31 * k_one};
        std::vector<std::int32_t>       out(3);
        EXPECT_EQ(fixed_stage{}.run(st, ws, catenae::span<const std::int32_t>(in), catenae::span<std::int32_t>(out)),
                  3u);
        EXPECT_EQ(out[0], k_max31);
        EXPECT_EQ(out[1], 1073741824);
        EXPECT_EQ(out[2], 1);
    }


    // @relation(CAT-OCTAVES-006, scope=function)
    TEST(octaves_to_frequency, NamesNoNegativeFrequency) {
        std::mt19937                                g(6);
        std::uniform_real_distribution<float>       octaves(-200.0f, 200.0f);
        std::uniform_int_distribution<std::int32_t> words(std::numeric_limits<std::int32_t>::min(), k_max31);
        for (int k = 0; k < 10000; ++k) {
            EXPECT_GE(octaves_to_frequency<float>::value(octaves(g)), 0.0f);
            EXPECT_GE(octaves_to_frequency<double>::value(static_cast<double>(octaves(g))), 0.0);
            EXPECT_GE(octaves_to_frequency<q7_24>::value(words(g)), 0);
        }
    }

} // namespace
