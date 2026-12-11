/// @file test_fft_lengths.cpp
/// @brief The real FFT at the lengths with a factor 3 or 5 (include/catenae/fft.h, src/fft_mixed.h).
//
// Copyright 2026 Timothy Place
//
// The own float and double engines take, beside the powers of two, the lengths 2^k times 3, 5 or
// 15 that are multiples of 8, from 24 to 2^20: the set. This battery holds them to the contract
// tests/test_fft.cpp holds the powers of two to, the same floors, and pins their bits, tables and
// the limit of a tone's error. An image of its own (tests/CMakeLists.txt). Hosted, it transforms
// every length of the set to 2^20, the 27 to 16384 by their constant tables and the rest by plans
// made at run time; under Hexagon's emulator to 65536; on the bare-metal legs those to 960 in
// both formats and 1920 in float, whose frames and tables their RAM and flash hold.

#include <array>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/fft.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/fft_engines.h"
#include "catenae_test/fft_reference.h"
#include "fft_fingerprints.h"

// The fingerprints assume every float and double operation rounds to its own format.
#if defined(FLT_EVAL_METHOD)
static_assert(FLT_EVAL_METHOD == 0, "catenae: evaluation in wider precision (x87) moves the FFT's output bits");
#endif

namespace {

#if CATENAE_TEST_OWN_FFT_F32 || CATENAE_TEST_OWN_FFT_F64
// The longest length the battery transforms: 2^20 hosted, 65536 under Hexagon's emulator, 4096 on
// the bare-metal legs (tests/CMakeLists.txt).
#ifndef CATENAE_TEST_MAX_FFT_N
#define CATENAE_TEST_MAX_FFT_N 1048576
#endif
    namespace pins = catenae_test::fft_fingerprints;

    using catenae_test::fft_frame_of;
    using catenae_test::fft_noise;
    using catenae_test::relative_error;

    constexpr std::size_t max_n = CATENAE_TEST_MAX_FFT_N;

    /// A bare-metal leg: its lengths end at 960 in both formats and 1920 in float.
    constexpr bool bare_metal = max_n < 8192u;

    /// The lengths of the set whose tables are constants, 24 to 16384.
    constexpr std::size_t constant_lengths[27] = {24u,   40u,   48u,   80u,   96u,   120u,  160u,   192u,   240u,
                                                  320u,  384u,  480u,  640u,  768u,  960u,  1280u,  1536u,  1920u,
                                                  2560u, 3072u, 3840u, 5120u, 6144u, 7680u, 10240u, 12288u, 15360u};

    /// Whether this leg transforms format S at length n.
    template <typename S>
    constexpr bool runs(std::size_t n) noexcept {
        return n <= max_n && (!bare_metal || n <= 960u || (std::is_same<S, float>::value && n == 1920u));
    }

    /// The set from 24 to `top`, ascending: 2^k f, f 3, 5 or 15, from 8 f.
    std::vector<std::size_t> the_set(std::size_t top) {
        std::vector<std::size_t> out;
        for (const std::size_t f : {3u, 5u, 15u}) {
            for (std::size_t n = 8u * f; n <= top && n <= 1048576u; n *= 2u) {
                out.push_back(n);
            }
        }
        for (std::size_t i = 1; i < out.size(); ++i) { // insertion sort: 45 lengths at most
            for (std::size_t j = i; j > 0u && out[j - 1u] > out[j]; --j) {
                std::swap(out[j - 1u], out[j]);
            }
        }
        return out;
    }

    /// The lengths of the set this leg transforms in format S.
    template <typename S>
    std::vector<std::size_t> lengths_run() {
        std::vector<std::size_t> out;
        for (const std::size_t n : the_set(max_n)) {
            if (runs<S>(n)) {
                out.push_back(n);
            }
        }
        return out;
    }

    /// f(std::integral_constant<std::size_t, N>{}) for each constant length N this leg runs in S:
    /// an image links only the tables it transforms.
    template <typename S, std::size_t N, typename F>
    void at_constant(F& f) {
        if constexpr (catenae::fft_accepts_constant<S>(N) && runs<S>(N)) {
            f(std::integral_constant<std::size_t, N>{});
        }
        else {
            static_cast<void>(f);
        }
    }

    template <typename S, typename F, std::size_t... I>
    void each_constant(F& f, std::index_sequence<I...>) {
        static_cast<void>(f); // GCC: set but not used, with an empty pack
        (at_constant<S, constant_lengths[I]>(f), ...);
    }

    template <typename S, typename F>
    void each_constant(F&& f) {
        each_constant<S>(f, std::make_index_sequence<27>{});
    }

    /// A plan of any length of the set and the storage it may view: the constant tables where the
    /// leg runs them, a plan made at run time otherwise.
    template <typename T>
    struct held_plan {
        std::vector<T>       storage;
        catenae::fft_plan<T> plan;
    };

    template <typename T>
    held_plan<T> plan_of(std::size_t n) {
        held_plan<T> held{{}, catenae::fft_plan<T>(catenae::fft_plan<T>::template of<4>())};
        bool         found = false;
        each_constant<T>([&](auto length) {
            constexpr std::size_t l = decltype(length)::value;
            if (n == l) {
                held.plan = catenae::fft_plan<T>(catenae::fft_plan<T>::template of<l>());
                found     = true;
            }
        });
        if (found) {
            return held;
        }
        held.storage.resize(catenae::fft_workspace_size<T>(n));
        const auto made = catenae::fft_plan<T>::from_spec(catenae::fft_spec{n},
                                                          catenae::span<T>(held.storage.data(), held.storage.size()));
        if (!made.has_value()) {
            ADD_FAILURE() << "no plan of length " << n;
            return held;
        }
        held.plan = *made;
        return held;
    }

    template <typename T>
    const char* format_name() {
        return std::is_same<T, float>::value ? "float" : "double";
    }

    template <typename T>
    class fft_set_formats : public ::testing::Test {};

#if CATENAE_TEST_OWN_FFT_F32 && CATENAE_TEST_OWN_FFT_F64
    using formats = ::testing::Types<float, double>;
#elif CATENAE_TEST_OWN_FFT_F32
    using formats = ::testing::Types<float>;
#else
    using formats = ::testing::Types<double>;
#endif
    TYPED_TEST_SUITE(fft_set_formats, formats, ); // the empty name generator: Clang asks for the third argument

    // ---- the lengths ----

    /// The set, generated apart from the predicates, as each format's predicates answer it.
    template <typename S>
    void expect_the_set_is_accepted() {
        std::size_t mixed = 0;
        for (std::size_t n = 8u; n <= 1048576u * 2u; n += 8u) {
            const bool  power = (n & (n - 1u)) == 0u;
            std::size_t f     = n;
            while ((f & 1u) == 0u) {
                f >>= 1u;
            }
            const bool in_set = n >= 24u && n <= 1048576u && (f == 3u || f == 5u || f == 15u);
            mixed += in_set ? 1u : 0u;
            ASSERT_EQ(catenae::fft_accepts<S>(n), (power && n <= 1048576u) || in_set) << n;
            ASSERT_EQ(catenae::fft_accepts_constant<S>(n), (power && n <= 65536u) || (in_set && n <= 16384u)) << n;
        }
        EXPECT_EQ(mixed, 45u);
        EXPECT_EQ(the_set(1048576u).size(), 45u);
    }

    // @relation(CAT-FFT-004, scope=function)
    TYPED_TEST(fft_set_formats, TheFloatingEnginesTakeTheSet) {
        using sample = TypeParam;
        static_assert(catenae::fft_accepts<sample>(24) && catenae::fft_accepts<sample>(960)
                          && catenae::fft_accepts<sample>(983040) && catenae::fft_accepts<sample>(786432),
                      "");
        static_assert(!catenae::fft_accepts<sample>(20) && !catenae::fft_accepts<sample>(12)
                          && !catenae::fft_accepts<sample>(968) && !catenae::fft_accepts<sample>(72)
                          && !catenae::fft_accepts<sample>(1572864) && !catenae::fft_accepts<sample>(1966080),
                      "");
        static_assert(catenae::fft_accepts_constant<sample>(15360) && catenae::fft_accepts_constant<sample>(24)
                          && catenae::fft_accepts_constant<sample>(65536),
                      "");
        static_assert(!catenae::fft_accepts_constant<sample>(20480) && !catenae::fft_accepts_constant<sample>(24576),
                      "");
        // The powers of two every format takes, unchanged.
        static_assert(!catenae::fft_supports(960) && !catenae::fft_has_tables(960) && catenae::fft_supports(1024), "");
        expect_the_set_is_accepted<sample>();
        std::vector<sample> storage(catenae::fft_workspace_size<sample>(960));
        for (const std::size_t n : {12u, 20u, 36u, 72u, 968u, 1572864u, 1966080u}) {
            const auto made = catenae::fft_plan<sample>::from_spec(
                catenae::fft_spec{n}, catenae::span<sample>(storage.data(), storage.size()));
            ASSERT_FALSE(made.has_value()) << n;
            EXPECT_EQ(made.error(), catenae::status::out_of_range) << n;
        }
        const auto small = catenae::fft_plan<sample>::from_spec(
            catenae::fft_spec{960},
            catenae::span<sample>(storage.data(), catenae::fft_workspace_size<sample>(960) - 1u));
        ASSERT_FALSE(small.has_value());
        EXPECT_EQ(small.error(), catenae::status::size_mismatch);
        const auto made = catenae::fft_plan<sample>::from_spec(catenae::fft_spec{960},
                                                               catenae::span<sample>(storage.data(), storage.size()));
        ASSERT_TRUE(made.has_value());
        EXPECT_EQ(made->size(), 960u);
#if CATENAE_TEST_MAX_FFT_N >= 1048576
        std::vector<sample> room(catenae::fft_workspace_size<sample>(983040));
        const auto          top = catenae::fft_plan<sample>::from_spec(catenae::fft_spec{983040},
                                                                       catenae::span<sample>(room.data(), room.size()));
        ASSERT_TRUE(top.has_value());
        EXPECT_EQ(top->size(), 983040u);
#endif
    }

    // @relation(CAT-FFT-004, scope=function)
    TEST(fft_set, FixedPointKeepsThePowersOfTwo) {
        static_assert(!catenae::fft_accepts<catenae::q15>(960) && !catenae::fft_accepts<catenae::q31>(960), "");
        static_assert(!catenae::fft_accepts_constant<catenae::q15>(960), "");
        static_assert(!catenae::fft_accepts_constant<catenae::q31>(960), "");
        static_assert(!catenae::fft_accepts<catenae::q31>(983040) && !catenae::fft_accepts<catenae::q15>(24), "");
        std::vector<std::int32_t> storage(catenae::fft_workspace_size<catenae::q31>(1024));
        const auto                made = catenae::fft_plan<catenae::q31>::from_spec(
            catenae::fft_spec{960}, catenae::span<std::int32_t>(storage.data(), storage.size()));
        ASSERT_FALSE(made.has_value());
        EXPECT_EQ(made.error(), catenae::status::out_of_range);
    }

    // ---- the transform ----

    // @relation(CAT-FFT-001, scope=function)
    TYPED_TEST(fft_set_formats, ForwardIsTheExpMinusDftAtTheShortLengths) {
        using sample = TypeParam;
        for (const std::size_t n : lengths_run<sample>()) {
            if (n > 240u) {
                break;
            }
            const std::vector<sample> x = fft_noise<sample>(n, 7u);
            auto                      a = fft_frame_of(x);
            plan_of<sample>(n).plan.forward(catenae::span<catenae::complex<sample>>(a.data(), a.size()));
            const std::vector<double> xd(x.begin(), x.end());
            const auto                ref = catenae_test::reference_dft(xd);
            // The powers of two's floors (tests/test_fft.cpp), which hold here.
            const double err = relative_error(a, ref, a.size());
            std::printf("[ floor ] %s N=%u forward vs DFT %.3g\n", format_name<sample>(), static_cast<unsigned>(n),
                        err);
            EXPECT_LT(err, (std::is_same<sample, float>::value ? 2.0e-7 : 6.1e-16)) << n;
            // DC and Nyquist are real: their imaginary parts are written as exact zeros.
            EXPECT_EQ(std::fpclassify(a[0].im), FP_ZERO) << n;
            EXPECT_EQ(std::fpclassify(a[n / 2u].im), FP_ZERO) << n;
        }
    }

    // @relation(CAT-FFT-001, scope=function)
    TYPED_TEST(fft_set_formats, AConstantLeavesEveryBinButDcExactlyZero) {
        using sample = TypeParam;
        for (const std::size_t n : lengths_run<sample>()) {
            // 11/16 and its sums of 2^k, 3 and 5 terms are exact: DC is n times it, exactly.
            const std::vector<sample> x(n, sample(0.6875));
            auto                      a = fft_frame_of(x);
            plan_of<sample>(n).plan.forward(catenae::span<catenae::complex<sample>>(a.data(), a.size()));
            EXPECT_EQ(a[0].re, static_cast<sample>(0.6875 * static_cast<double>(n))) << n;
            EXPECT_EQ(std::fpclassify(a[0].im), FP_ZERO) << n;
            std::size_t nonzero = 0;
            for (std::size_t k = 1; k <= n / 2u; ++k) {
                nonzero += std::fpclassify(a[k].re) == FP_ZERO && std::fpclassify(a[k].im) == FP_ZERO ? 0u : 1u;
            }
            EXPECT_EQ(nonzero, 0u) << n;
        }
    }

    // @relation(CAT-FFT-002, scope=function)
    TYPED_TEST(fft_set_formats, InverseReturnsItsExponentAndRoundTrips) {
        using sample = TypeParam;
        double worst = 0.0;
        for (const std::size_t n : lengths_run<sample>()) {
            const std::vector<sample> x    = fft_noise<sample>(n, 11u);
            auto                      a    = fft_frame_of(x);
            const auto                held = plan_of<sample>(n);
            held.plan.forward(catenae::span<catenae::complex<sample>>(a.data(), a.size()));
            const int e = held.plan.inverse(catenae::span<catenae::complex<sample>>(a.data(), a.size()));
            ASSERT_EQ(e, 1) << n;
            // frame x 2^e = N x, so x = frame x 2^e / N.
            const double scale = std::ldexp(1.0, e) / static_cast<double>(n);
            double       here  = 0.0;
            for (std::size_t i = 0; i < n / 2u; ++i) {
                here =
                    std::fmax(here, std::fabs(static_cast<double>(a[i].re) * scale - static_cast<double>(x[2u * i])));
                here = std::fmax(here,
                                 std::fabs(static_cast<double>(a[i].im) * scale - static_cast<double>(x[2u * i + 1u])));
            }
            EXPECT_LT(here, (std::is_same<sample, float>::value ? 1.0e-6 : 2.0e-15)) << n;
            worst = std::fmax(worst, here);
        }
        std::printf("[ floor ] %s round trip, the worst over the set run %.3g\n", format_name<sample>(), worst);
    }

    // @relation(CAT-FFT-010, scope=function)
    TYPED_TEST(fft_set_formats, TheFormGivenAScratchIgnoresIt) {
        using sample            = TypeParam;
        using cx                = catenae::complex<sample>;
        constexpr std::size_t n = 960;
        static_assert(catenae::fft_scratch_size<sample>(n) == 0u, "");
        constexpr auto fixed = catenae::fft_plan<sample>::template of<n>();
        const auto     x     = fft_noise<sample>(n, 13u);
        auto           a     = fft_frame_of(x);
        auto           b     = fft_frame_of(x);
        using scratch        = typename catenae::fft_plan<sample>::scratch_type;
        fixed.forward(catenae::span<cx>(a.data(), a.size()));
        fixed.forward(catenae::span<cx>(b.data(), b.size()), catenae::span<scratch>());
        EXPECT_EQ(std::memcmp(a.data(), b.data(), a.size() * sizeof(cx)), 0);
        EXPECT_EQ(fixed.inverse(catenae::span<cx>(a.data(), a.size())), 1);
        EXPECT_EQ(fixed.inverse(catenae::span<cx>(b.data(), b.size()), catenae::span<scratch>()), 1);
        EXPECT_EQ(std::memcmp(a.data(), b.data(), a.size() * sizeof(cx)), 0);
    }

    // @relation(CAT-FFT-008, scope=function)
    TYPED_TEST(fft_set_formats, AFixedPlanAtANewLengthIsThePlanForAnyLength) {
        using sample                = TypeParam;
        using cx                    = catenae::complex<sample>;
        constexpr std::size_t n     = 480;
        constexpr auto        fixed = catenae::fft_plan<sample>::template of<n>();
        static_assert(decltype(fixed)::size() == n && decltype(fixed)::bins == n / 2u + 1u, "");
        const auto                  v = fft_frame_of(fft_noise<sample>(n, 21u));
        std::array<cx, n / 2u + 1u> by_array{};
        std::vector<cx>             by_plan(v);
        for (std::size_t i = 0; i < v.size(); ++i) {
            by_array[i] = v[i];
        }
        // The constant plan's own path and the plan for any length's dispatch, the same bits.
        fixed.forward(by_array);
        const catenae::fft_plan<sample> any(fixed);
        any.forward(catenae::span<cx>(by_plan.data(), by_plan.size()));
        EXPECT_EQ(std::memcmp(by_array.data(), by_plan.data(), sizeof by_array), 0);
        EXPECT_EQ(fixed.inverse(by_array), 1);
        EXPECT_EQ(any.inverse(catenae::span<cx>(by_plan.data(), by_plan.size())), 1);
        EXPECT_EQ(std::memcmp(by_array.data(), by_plan.data(), sizeof by_array), 0);
    }

    // @relation(CAT-FFT-009, scope=function)
    TYPED_TEST(fft_set_formats, AFrameOfAnotherSizeFailsTheBoundaryCheckAtANewLength) {
        using sample = TypeParam;
        using cx     = catenae::complex<sample>;
        std::vector<cx>       frame(482, cx{sample(1), sample(2)});
        const std::vector<cx> before = frame;
        const auto            plan   = catenae::fft_plan<sample>(catenae::fft_plan<sample>::template of<960>());
        CATENAE_EXPECT_CHECK(catenae::check::fft_frame_size, plan.forward(catenae::span<cx>(frame.data(), 480)));
        CATENAE_EXPECT_CHECK(catenae::check::fft_frame_size, plan.forward(catenae::span<cx>(frame.data(), 482)));
        CATENAE_EXPECT_CHECK(catenae::check::fft_frame_size,
                             static_cast<void>(plan.inverse(catenae::span<cx>(frame.data(), 480))));
        EXPECT_EQ(std::memcmp(frame.data(), before.data(), frame.size() * sizeof(cx)), 0);
        CATENAE_EXPECT_NO_CHECK(plan.forward(catenae::span<cx>(frame.data(), 481)));
    }

#if CATENAE_TEST_OWN_FFT_F32 && CATENAE_TEST_OWN_FFT_F64
    // @relation(CAT-FFT-001, scope=function)
    TEST(fft_set_floor, FloatTracksDoubleAt960) {
        constexpr std::size_t n  = 960;
        const auto            xf = fft_noise<float>(n, 3u);
        const auto            xd = fft_noise<double>(n, 3u);
        auto                  af = fft_frame_of(xf);
        auto                  ad = fft_frame_of(xd);
        catenae::fft_plan<float>::of<n>().forward(catenae::span<catenae::complex<float>>(af.data(), af.size()));
        catenae::fft_plan<double>::of<n>().forward(catenae::span<catenae::complex<double>>(ad.data(), ad.size()));
        const double err = relative_error(af, ad, af.size());
        std::printf("[ floor ] float vs double N=960 forward %.3g\n", err);
        EXPECT_LT(err, 2.25e-7); // the powers of two's floor at 512 (tests/test_fft.cpp)
    }
#endif

#if CATENAE_TEST_MAX_FFT_N > 65536 && CATENAE_TEST_OWN_FFT_F32 && CATENAE_TEST_OWN_FFT_F64
    // @relation(CAT-FFT-001, scope=function)
    TEST(fft_set_floor, TheLongestLengthTracksTheDftAndDouble) {
        // 983,040, a plan made at run time; hosted legs only (CATENAE_TEST_MAX_FFT_N).
        constexpr std::size_t n  = 983040;
        const auto            xf = fft_noise<float>(n, 3u);
        const auto            xd = fft_noise<double>(n, 3u);
        auto                  af = fft_frame_of(xf);
        auto                  ad = fft_frame_of(xd);
        plan_of<float>(n).plan.forward(catenae::span<catenae::complex<float>>(af.data(), af.size()));
        plan_of<double>(n).plan.forward(catenae::span<catenae::complex<double>>(ad.data(), ad.size()));
        const double float_err = relative_error(af, ad, af.size());
        // Sixteen bins of the double forward against the compensated DFT, spread over the band.
        std::vector<catenae::complex<double>> got;
        std::vector<catenae::complex<double>> want;
        for (std::size_t i = 0; i < 16u; ++i) {
            const std::size_t k = (i * (n / 2u)) / 15u;
            got.push_back(ad[k]);
            want.push_back(catenae_test::reference_bin(xd, k));
        }
        const double double_err = relative_error(got, want, got.size());
        std::printf("[ floor ] N=%u float vs double %.3g, double vs DFT (16 bins) %.3g\n", static_cast<unsigned>(n),
                    float_err, double_err);
        // The powers of two's floors at 2^17 to 2^20 (tests/test_fft.cpp).
        EXPECT_LT(float_err, 3.2e-7);
        EXPECT_LT(double_err, 6.7e-16);
    }
#endif

    // What an image links is the link's to show: on the Cortex-M legs, whose link keeps only what
    // is reached, link_gate.PowerOfTwoFftImagesLinkNoMixedPath holds the images that transform by
    // constant plans at powers of two to holding no symbol of the transform at the set's lengths,
    // and link_gate.APlanMadeAtRunTimeLinksTheMixedPath shows a plan made at run time holds it
    // (bench/CMakeLists.txt). Here, the two paths: one plan type made at run time reaches each, as
    // the constant plans of its length do.
    //
    // @relation(CAT-FFT-012, scope=function)
    TYPED_TEST(fft_set_formats, APlanMadeAtRunTimeReachesEitherPath) {
        using sample = TypeParam;
        using cx     = catenae::complex<sample>;
        for (const std::size_t n : {512u, 960u}) {
            std::vector<sample> storage(catenae::fft_workspace_size<sample>(n));
            const auto          made = catenae::fft_plan<sample>::from_spec(
                catenae::fft_spec{n}, catenae::span<sample>(storage.data(), storage.size()));
            ASSERT_TRUE(made.has_value()) << n;
            const auto x = fft_noise<sample>(n, 17u);
            auto       a = fft_frame_of(x);
            auto       b = fft_frame_of(x);
            made->forward(catenae::span<cx>(a.data(), a.size()));
            if (n == 512u) {
                catenae::fft_plan<sample>::template of<512>().forward(catenae::span<cx>(b.data(), b.size()));
            }
            else {
                catenae::fft_plan<sample>::template of<960>().forward(catenae::span<cx>(b.data(), b.size()));
            }
            EXPECT_EQ(std::memcmp(a.data(), b.data(), a.size() * sizeof(cx)), 0) << n;
        }
    }

    // ---- the bits ----

    /// The pins of length n in format T, or 0 where the table has no row for it.
    template <typename T>
    std::uint64_t pin_of(std::size_t n) {
        for (const auto& row : pins::mixed_pins) {
            if (row.n == n) {
                return std::is_same<T, float>::value ? row.float_pin : row.double_pin;
            }
        }
        return 0u;
    }

    // @relation(CAT-FFT-003, scope=function)
    TYPED_TEST(fft_set_formats, OutputBitsAreThePinsAtEveryLengthRun) {
        using sample        = TypeParam;
        std::size_t checked = 0;
        for (const std::size_t n : lengths_run<sample>()) {
            const std::uint64_t got = catenae_test::fft_fingerprint(plan_of<sample>(n).plan, pins::seed);
            // Plain unsigned: newlib's printf on the bare-metal legs parses neither %zu nor PRIx64.
            std::printf("[ fingerprint ] %s N=%u 0x%08x%08x\n", format_name<sample>(), static_cast<unsigned>(n),
                        static_cast<unsigned>(got >> 32u), static_cast<unsigned>(got & 0xffffffffu));
            EXPECT_EQ(got, pin_of<sample>(n)) << n;
            ++checked;
        }
        EXPECT_GE(checked, 13u) << "every leg runs the set to 960";
        EXPECT_TRUE(max_n < 1048576u || checked == 45u) << "the hosted sweep runs the 45 lengths";
    }

    // ---- the tables ----

    // @relation(CAT-FFT-005, scope=function)
    TYPED_TEST(fft_set_formats, APlanMadeAtRunTimeHoldsTheConstantTables) {
        using sample        = TypeParam;
        std::size_t checked = 0;
        each_constant<sample>([&](auto length) {
            constexpr std::size_t n = decltype(length)::value;
            std::vector<sample>   storage(catenae::fft_workspace_size<sample>(n));
            const auto            made = catenae::fft_plan<sample>::from_spec(
                catenae::fft_spec{n}, catenae::span<sample>(storage.data(), storage.size()));
            ASSERT_TRUE(made.has_value()) << n;
            const auto& constant = catenae::fft_tables<sample, n>::values;
            ASSERT_EQ(constant.size(), storage.size()) << n;
            EXPECT_EQ(std::memcmp(constant.data(), storage.data(), storage.size() * sizeof(sample)), 0) << n;
            // And the transform, bit for bit.
            const auto x = fft_noise<sample>(n, 5u);
            auto       a = fft_frame_of(x);
            auto       b = fft_frame_of(x);
            made->forward(catenae::span<catenae::complex<sample>>(a.data(), a.size()));
            catenae::fft_plan<sample>::template of<n>().forward(
                catenae::span<catenae::complex<sample>>(b.data(), b.size()));
            EXPECT_EQ(std::memcmp(a.data(), b.data(), a.size() * sizeof a[0]), 0) << n;
            ++checked;
        });
        EXPECT_GE(checked, 13u);
        EXPECT_TRUE(max_n < 65536u || checked == 27u);
    }

    /// The module constants sin 2 pi/3, sqrt 5 / 4, sin 2 pi/5 and sin 4 pi/5, correctly rounded
    /// (each from 80 decimal digits: sqrt 3 / 2, sqrt 5 / 4, sqrt(10 + 2 sqrt 5) / 4 and
    /// sqrt(10 - 2 sqrt 5) / 4).
    template <typename T>
    std::array<T, 4> module_constants() {
        if constexpr (std::is_same<T, float>::value) {
            return {0x1.bb67aep-1f, 0x1.1e377ap-1f, 0x1.e6f0e2p-1f, 0x1.2cf230p-1f};
        }
        else {
            return {0x1.bb67ae8584caap-1, 0x1.1e3779b97f4a8p-1, 0x1.e6f0e134454ffp-1, 0x1.2cf2304755a5ep-1};
        }
    }

    // @relation(CAT-FFT-013, scope=function)
    TYPED_TEST(fft_set_formats, ANewLengthsTableHoldsTheModuleConstantsThePowerOfTwosKernelAndTheLeaders) {
        using sample        = TypeParam;
        std::size_t checked = 0;
        each_constant<sample>([&](auto length) {
            constexpr std::size_t n     = decltype(length)::value;
            constexpr std::size_t f     = catenae::detail::fft_odd_part(n);
            constexpr std::size_t l     = n / 2u / f;
            constexpr std::size_t m     = n / 2u;
            const auto&           table = catenae::fft_tables<sample, n>::values;
            // The constants after the post table, zero where f has no such factor.
            const auto c = module_constants<sample>();
            EXPECT_EQ(table[m], f % 3u == 0u ? c[0] : sample(0)) << n;
            for (std::size_t i = 1; i < 4u; ++i) {
                EXPECT_EQ(table[m + i], f % 5u == 0u ? c[i] : sample(0)) << n << " " << i;
            }
            // The kernel's twiddles at L, the power of two 2L's: its table after its post table.
            constexpr std::size_t kernel = catenae::detail::fft_kernel_table_size(l);
            const auto&           power  = catenae::fft_tables<sample, 2u * l>::values;
            static_assert(power.size() == l + kernel, "");
            EXPECT_EQ(std::memcmp(table.data() + m + 4u, power.data() + l, kernel * sizeof(sample)), 0) << n;
            // The leaders: the least index of each cycle longer than one of i -> f i mod (M - 1),
            // 0 < i < M - 1, found by marking each cycle as it is walked.
            std::vector<std::size_t> leaders;
            std::vector<bool>        seen(m, false);
            for (std::size_t i = 1; i + 1u < m; ++i) {
                if (seen[i]) {
                    continue;
                }
                std::size_t length_of = 0;
                std::size_t j         = i;
                do {
                    seen[j] = true;
                    j       = (f * j) % (m - 1u);
                    ++length_of;
                } while (j != i);
                if (length_of > 1u) {
                    leaders.push_back(i);
                }
            }
            const std::size_t count_at = m + 4u + kernel;
            ASSERT_EQ(table.size(), count_at + 1u + leaders.size()) << n;
            EXPECT_EQ(static_cast<std::size_t>(table[count_at]), leaders.size()) << n;
            for (std::size_t i = 0; i < leaders.size(); ++i) {
                EXPECT_EQ(static_cast<std::size_t>(table[count_at + 1u + i]), leaders[i]) << n << " " << i;
            }
            ++checked;
        });
        EXPECT_GE(checked, 13u);
    }

#if LDBL_MANT_DIG >= 64 && !defined(CATENAE_TEST_EMULATED)
    // @relation(CAT-FFT-013, scope=function)
    TYPED_TEST(fft_set_formats, ANewLengthsAnglesAreItsTrigonometrys) {
        // Entry k < N/4 of the post table is (1 - sin theta) / 2 and cos(theta) / 2, theta = 2 pi
        // k / N, against long double's functions at the first octant's angle, 1 - cos as 2 sin^2 of
        // the half angle. In float each is the reference rounded. In double the worst is 0.5036 ulp
        // against __float128 (docs/sketches/fft_lengths/audit_checks.sh trig21), and x87's long
        // double resolves it to about a thousandth of an ulp (0.5044 measured here), so the bound
        // is 0.5036 and 2^-10.
        using sample                 = TypeParam;
        const long double pi         = 3.14159265358979323846264338327950288L;
        double            ulps_worst = 0.0;
        std::size_t       wrong      = 0;
        for (const std::size_t n : lengths_run<sample>()) {
            std::vector<sample> table(catenae::fft_workspace_size<sample>(n));
            ASSERT_TRUE(catenae::fft_plan<sample>::from_spec(catenae::fft_spec{n},
                                                             catenae::span<sample>(table.data(), table.size()))
                            .has_value());
            for (std::size_t k = 0; k < n / 4u; ++k) {
                const bool        low = k <= n / 8u;
                const std::size_t b   = low ? k : n / 4u - k;
                const long double t   = 2.0L * pi * static_cast<long double>(b) / static_cast<long double>(n);
                const long double s   = std::sin(t / 2.0L);
                const long double re  = low ? (1.0L - std::sin(t)) / 2.0L : s * s;
                const long double im  = (low ? std::cos(t) : std::sin(t)) / 2.0L;
                for (const auto& pair : {std::make_pair(table[2u * k], re), std::make_pair(table[2u * k + 1u], im)}) {
                    if constexpr (std::is_same<sample, float>::value) {
                        const float want = static_cast<float>(pair.second);
                        wrong += std::memcmp(&pair.first, &want, sizeof want) == 0 ? 0u : 1u;
                    }
                    else {
                        const double ulp = std::ldexp(1.0, std::ilogb(static_cast<double>(pair.second)) - 52);
                        const double err =
                            static_cast<double>(std::fabs(static_cast<long double>(pair.first) - pair.second)) / ulp;
                        ulps_worst = std::fmax(ulps_worst, err);
                    }
                }
            }
        }
        std::printf("[ angles ] %s: %u not correctly rounded, the worst %.4f ulp\n", format_name<sample>(),
                    static_cast<unsigned>(wrong), ulps_worst);
        EXPECT_EQ(wrong, 0u);
        EXPECT_LE(ulps_worst, 0.5036 + 0x1p-10);
    }
#endif

    // ---- a tone's error ----

#if !defined(CATENAE_TEST_EMULATED) && CATENAE_TEST_OWN_FFT_F32 && CATENAE_TEST_OWN_FFT_F64
    /// The tones' generator: xorshift64, a double in [0, 1) from each word's top 53 bits.
    struct tone_source {
        std::uint64_t s;

        double next() {
            s ^= s << 13u;
            s ^= s >> 7u;
            s ^= s << 17u;
            return static_cast<double>(s >> 11u) * 0x1p-53;
        }
    };

    /// A tone of a random frequency, 0 to N/2 cycles in the segment, and a random phase.
    std::vector<double> tone(std::size_t n, tone_source& source) {
        const double        two_pi = 6.283185307179586476925286766559;
        const double        nu     = source.next() * static_cast<double>(n / 2u);
        const double        phi    = source.next() * two_pi;
        std::vector<double> x(n);
        for (std::size_t i = 0; i < n; ++i) {
            x[i] = std::cos(two_pi * nu * static_cast<double>(i) / static_cast<double>(n) + phi);
        }
        return x;
    }

    /// The lengths the limit is measured over: the powers of two and the set, 16 to 8192.
    std::vector<std::size_t> tone_lengths() {
        std::vector<std::size_t> out;
        for (std::size_t n = 16u; n <= 8192u; n *= 2u) {
            out.push_back(n);
        }
        for (const std::size_t n : the_set(8192u)) {
            out.push_back(n);
        }
        return out;
    }

    constexpr std::size_t tones = 900;

    /// A plan made at run time (the powers of two's bits are their constants', CAT-FFT-005).
    template <typename T>
    struct made_plan {
        std::vector<T>       storage;
        catenae::fft_plan<T> plan;

        explicit made_plan(std::size_t n)
        : storage(catenae::fft_workspace_size<T>(n))
        , plan(*catenae::fft_plan<T>::from_spec(catenae::fft_spec{n},
                                                catenae::span<T>(storage.data(), storage.size()))) {}
    };

    // @relation(CAT-FFT-011, scope=function)
    TEST(fft_set_limit, AFloatTonesErrorAtANewLengthAgainstThePowersOfTwo) {
        // Each tone rounded to float, its forward against the double engine's of the same values,
        // whose error is a billionth of float's: the worst rms error over the tones at each length.
        double power_worst = 0.0;
        double new_worst   = 0.0;
        for (const std::size_t n : tone_lengths()) {
            const made_plan<float>  pf(n);
            const made_plan<double> pd(n);
            tone_source             source{0x9e3779b97f4a7c15u ^ n};
            double                  worst = 0.0;
            for (std::size_t t = 0; t < tones; ++t) {
                const std::vector<double> x = tone(n, source);
                std::vector<float>        xf(n);
                std::vector<double>       xd(n);
                for (std::size_t i = 0; i < n; ++i) {
                    xf[i] = static_cast<float>(x[i]);
                    xd[i] = static_cast<double>(xf[i]);
                }
                auto af = fft_frame_of(xf);
                auto ad = fft_frame_of(xd);
                pf.plan.forward(catenae::span<catenae::complex<float>>(af.data(), af.size()));
                pd.plan.forward(catenae::span<catenae::complex<double>>(ad.data(), ad.size()));
                worst = std::fmax(worst, relative_error(af, ad, af.size()));
            }
            double& by = (n & (n - 1u)) == 0u ? power_worst : new_worst;
            by         = std::fmax(by, worst);
        }
        const double ratio = new_worst / power_worst;
        std::printf("[ limit ] float tones (%u each): powers of two %.3g, the set %.3g, ratio %.3f\n",
                    static_cast<unsigned>(tones), power_worst, new_worst, ratio);
        EXPECT_LT(ratio, 1.15);
    }

#if LDBL_MANT_DIG == 64 // x87's extended format, in hardware: a binary128 in software is too slow here
    /// A complex value in long double.
    struct lcx {
        long double re;
        long double im;
    };

    /// The DFT of n values at in[0], in[stride], ..., out[k] = sum in[j stride] W^(j k), W = exp(-i 2 pi
    /// / n), by decimation in time over the factors 2, 3 and 5; roots[j] = exp(-i 2 pi j / N) for
    /// the full length N, read at a stride of N / n.
    void long_dft(const lcx* in, std::size_t stride, lcx* out, std::size_t n, const std::vector<lcx>& roots,
                  std::size_t step) {
        if (n == 1u) {
            out[0] = in[0];
            return;
        }
        const std::size_t p = n % 2u == 0u ? 2u : (n % 3u == 0u ? 3u : 5u);
        const std::size_t m = n / p;
        for (std::size_t r = 0; r < p; ++r) {
            long_dft(in + r * stride, stride * p, out + r * m, m, roots, step * p);
        }
        // r k < n, so W_n^(r k) is roots[r k step]; W_p^(r q) is roots[((r q) mod p) N / p].
        const std::size_t turn = m * step;
        lcx               t[5];
        for (std::size_t k = 0; k < m; ++k) {
            for (std::size_t r = 0; r < p; ++r) {
                const lcx w = roots[r * k * step];
                const lcx v = out[r * m + k];
                t[r]        = {v.re * w.re - v.im * w.im, v.re * w.im + v.im * w.re};
            }
            if (p == 2u) {
                out[k]     = {t[0].re + t[1].re, t[0].im + t[1].im};
                out[k + m] = {t[0].re - t[1].re, t[0].im - t[1].im};
                continue;
            }
            for (std::size_t q = 0; q < p; ++q) {
                lcx sum{0.0L, 0.0L};
                for (std::size_t r = 0; r < p; ++r) {
                    const lcx w = roots[((r * q) % p) * turn];
                    sum.re += t[r].re * w.re - t[r].im * w.im;
                    sum.im += t[r].re * w.im + t[r].im * w.re;
                }
                out[k + q * m] = sum;
            }
        }
    }

    /// The rms error of double bins a against long double bins b, the difference taken in long double.
    double long_relative_error(const std::vector<catenae::complex<double>>& a, const std::vector<lcx>& b) {
        long double num = 0.0L;
        long double den = 0.0L;
        for (std::size_t k = 0; k < a.size(); ++k) {
            const long double dr = static_cast<long double>(a[k].re) - b[k].re;
            const long double di = static_cast<long double>(a[k].im) - b[k].im;
            num += dr * dr + di * di;
            den += b[k].re * b[k].re + b[k].im * b[k].im;
        }
        return static_cast<double>(std::sqrt(num / den));
    }

    // @relation(CAT-FFT-011, scope=function)
    TEST(fft_set_limit, ADoubleTonesErrorAtANewLengthAgainstThePowersOfTwo) {
        // Each tone's forward in double against a transform in long double of the same values, the
        // difference taken in long double. Two tones share a complex transform, x_a + i x_b, whose
        // bins Z give X_a[k] = (Z[k] + conj Z[N - k]) / 2 and X_b[k] = (Z[k] - conj Z[N - k]) / 2i.
        const long double pi          = 3.14159265358979323846264338327950288L;
        double            power_worst = 0.0;
        double            new_worst   = 0.0;
        for (const std::size_t n : tone_lengths()) {
            const made_plan<double> pd(n);
            std::vector<lcx>        roots(n);
            for (std::size_t j = 0; j < n; ++j) {
                const long double t = 2.0L * pi * static_cast<long double>(j) / static_cast<long double>(n);
                roots[j]            = {std::cos(t), -std::sin(t)};
            }
            tone_source      source{0x9e3779b97f4a7c15u ^ n};
            std::vector<lcx> in(n);
            std::vector<lcx> z(n);
            std::vector<lcx> want_a(n / 2u + 1u);
            std::vector<lcx> want_b(n / 2u + 1u);
            double           worst = 0.0;
            for (std::size_t t = 0; t < tones; t += 2u) {
                const std::vector<double> xa = tone(n, source);
                const std::vector<double> xb = tone(n, source);
                for (std::size_t i = 0; i < n; ++i) {
                    in[i] = {static_cast<long double>(xa[i]), static_cast<long double>(xb[i])};
                }
                long_dft(in.data(), 1u, z.data(), n, roots, 1u);
                for (std::size_t k = 0; k <= n / 2u; ++k) {
                    const lcx u = z[k];
                    const lcx v = z[(n - k) % n];
                    want_a[k]   = {(u.re + v.re) / 2.0L, (u.im - v.im) / 2.0L};
                    want_b[k]   = {(u.im + v.im) / 2.0L, (v.re - u.re) / 2.0L};
                }
                auto a = fft_frame_of(xa);
                auto b = fft_frame_of(xb);
                pd.plan.forward(catenae::span<catenae::complex<double>>(a.data(), a.size()));
                pd.plan.forward(catenae::span<catenae::complex<double>>(b.data(), b.size()));
                worst = std::fmax(worst, std::fmax(long_relative_error(a, want_a), long_relative_error(b, want_b)));
            }
            double& by = (n & (n - 1u)) == 0u ? power_worst : new_worst;
            by         = std::fmax(by, worst);
        }
        const double ratio = new_worst / power_worst;
        std::printf("[ limit ] double tones (%u each): powers of two %.3g, the set %.3g, ratio %.3f\n",
                    static_cast<unsigned>(tones), power_worst, new_worst, ratio);
        EXPECT_LT(ratio, 1.18);
    }
#endif
#endif

#endif

} // namespace
