/// @file test_fft.cpp
/// @brief The real FFT's contract (include/catenae/fft.h).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>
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
// the bare-metal legs, whose RAM holds no 65536-point double frame (tests/CMakeLists.txt).
#ifndef CATENAE_TEST_MAX_FFT_N
#define CATENAE_TEST_MAX_FFT_N 1048576
#endif
    namespace pins = catenae_test::fft_fingerprints;

    using catenae_test::reference_dft;
    using catenae_test::relative_error;

    template <typename T>
    std::vector<T> noise(std::size_t n, std::uint32_t seed) {
        return catenae_test::fft_noise<T>(n, seed);
    }

    template <typename T>
    std::vector<catenae::complex<T>> frame_of(const std::vector<T>& x) {
        return catenae_test::fft_frame_of(x);
    }

    constexpr std::size_t max_n = CATENAE_TEST_MAX_FFT_N;
    // The longest constant tables the battery names: to 65536 hosted and on Hexagon, to 256 on the
    // bare-metal legs, whose longer plans are made at run time into RAM, the same bits (CAT-FFT-005,
    // checked at every length where the constants are): the M55's 2 MB code region holds the
    // battery only so.
    constexpr std::size_t max_constant = max_n < 8192u ? 256u : 65536u;

    /// A plan of any length and the storage it may view: the constant tables to 65536, a plan made
    /// at run time beyond.
    template <typename T>
    struct held_plan {
        std::vector<T>       storage;
        catenae::fft_plan<T> plan;
    };

    /// The constant plan of length n, for the lengths to the battery's longest: an image links
    /// only the tables it transforms (a bare-metal leg's flash holds no 65536-point table).
    template <typename T, std::size_t L>
    bool fixed_plan_of(std::size_t n, catenae::fft_plan<T>& plan) {
        if constexpr (L <= max_n && L <= max_constant && L <= catenae::fft_max_table_size) {
            if (n == L) {
                plan = catenae::fft_plan<T>(catenae::fft_plan<T>::template of<L>());
                return true;
            }
            return fixed_plan_of<T, 2u * L>(n, plan);
        }
        else {
            static_cast<void>(n);
            static_cast<void>(plan);
            return false;
        }
    }

    template <typename T>
    held_plan<T> plan_of(std::size_t n) {
        held_plan<T> held{{}, catenae::fft_plan<T>(catenae::fft_plan<T>::template of<4>())};
        if (fixed_plan_of<T, 4u>(n, held.plan)) {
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
    class fft_formats : public ::testing::Test {};

    // The formats this build gives the own engines (catenae_test/fft_engines.h).
#if CATENAE_TEST_OWN_FFT_F32 && CATENAE_TEST_OWN_FFT_F64
    using formats = ::testing::Types<float, double>;
#elif CATENAE_TEST_OWN_FFT_F32
    using formats = ::testing::Types<float>;
#else
    using formats = ::testing::Types<double>;
#endif
    TYPED_TEST_SUITE(fft_formats, formats, ); // the empty name generator: Clang asks for the third argument

    // @relation(CAT-FFT-001, scope=function)
    TYPED_TEST(fft_formats, ForwardIsTheExpMinusDftWithEveryBinStored) {
        using sample = TypeParam;
        for (std::size_t n = 4; n <= 256; n *= 2u) {
            const std::vector<sample> x = noise<sample>(n, 7u);
            auto                      a = frame_of(x);
            plan_of<sample>(n).plan.forward(catenae::span<catenae::complex<sample>>(a.data(), a.size()));
            std::vector<double> xd(x.begin(), x.end());
            const auto          ref = reference_dft(xd);
            // The floors, measured on x86-64 (printed below) and pinned at twice the worst.
            const double err = relative_error(a, ref, a.size());
            std::printf("[ floor ] %s N=%u forward vs DFT %.3g\n",
                        std::is_same<sample, float>::value ? "float" : "double", static_cast<unsigned>(n), err);
            EXPECT_LT(err, (std::is_same<sample, float>::value ? 2.0e-7 : 6.1e-16)) << n;
            // DC and Nyquist are real: their imaginary parts are written as exact zeros.
            EXPECT_EQ(std::fpclassify(a[0].im), FP_ZERO) << n;
            EXPECT_EQ(std::fpclassify(a[n / 2u].im), FP_ZERO) << n;
        }
    }

    // @relation(CAT-FFT-001, scope=function)
    TYPED_TEST(fft_formats, ATonesBinsAreWhereExpMinusPutsThem) {
        using sample            = TypeParam;
        constexpr std::size_t n = 64;
        // x[j] = sin(2 pi 5 j / 64): X[5] = -i N/2 under exp(-i), +i N/2 under exp(+i).
        std::vector<sample> x(n);
        for (std::size_t j = 0; j < n; ++j) {
            x[j] = static_cast<sample>(std::sin(6.283185307179586 * 5.0 * static_cast<double>(j) / 64.0));
        }
        auto a = frame_of(x);
        catenae::fft_plan<sample>::template of<n>().forward(
            catenae::span<catenae::complex<sample>>(a.data(), a.size()));
        EXPECT_NEAR(static_cast<double>(a[5].im), -32.0, 1e-4);
        EXPECT_NEAR(static_cast<double>(a[5].re), 0.0, 1e-4);
        for (std::size_t k = 0; k <= n / 2u; ++k) {
            if (k != 5u) {
                EXPECT_NEAR(static_cast<double>(a[k].re), 0.0, 1e-4) << k;
                EXPECT_NEAR(static_cast<double>(a[k].im), 0.0, 1e-4) << k;
            }
        }
    }

    // @relation(CAT-FFT-002, scope=function)
    TYPED_TEST(fft_formats, InverseReturnsItsExponentAndRoundTrips) {
        using sample = TypeParam;
        for (std::size_t n = 4; n <= max_n; n *= 2u) {
            const std::vector<sample> x    = noise<sample>(n, 11u);
            auto                      a    = frame_of(x);
            const auto                held = plan_of<sample>(n);
            const auto&               plan = held.plan;
            plan.forward(catenae::span<catenae::complex<sample>>(a.data(), a.size()));
            const int e = plan.inverse(catenae::span<catenae::complex<sample>>(a.data(), a.size()));
            ASSERT_EQ(e, 1) << n;
            // frame x 2^e = N x, so x = frame x 2^e / N.
            const double scale = std::ldexp(1.0, e) / static_cast<double>(n);
            double       worst = 0.0;
            for (std::size_t i = 0; i < n / 2u; ++i) {
                worst =
                    std::fmax(worst, std::fabs(static_cast<double>(a[i].re) * scale - static_cast<double>(x[2u * i])));
                worst = std::fmax(
                    worst, std::fabs(static_cast<double>(a[i].im) * scale - static_cast<double>(x[2u * i + 1u])));
            }
            EXPECT_LT(worst, (std::is_same<sample, float>::value ? 1.0e-6 : 2.0e-15)) << n;
        }
    }

    // @relation(CAT-FFT-002, scope=function)
    TYPED_TEST(fft_formats, InverseIsTheUnnormalizedExpPlusSum) {
        using sample            = TypeParam;
        constexpr std::size_t n = 32;
        // One bin: X[3] = 1 - 2i (and its conjugate at 29, implied). The inverse is
        // 2 Re((1 - 2i) exp(+i 2 pi 3 j / 32)) = 2 cos(theta) + 4 sin(theta).
        std::vector<catenae::complex<sample>> a(n / 2u + 1u, catenae::complex<sample>{sample(0), sample(0)});
        a[3]        = {sample(1), sample(-2)};
        const int e = catenae::fft_plan<sample>::template of<n>().inverse(
            catenae::span<catenae::complex<sample>>(a.data(), a.size()));
        for (std::size_t j = 0; j < n; ++j) {
            const double theta = 6.283185307179586 * 3.0 * static_cast<double>(j) / 32.0;
            const double want  = 2.0 * std::cos(theta) + 4.0 * std::sin(theta);
            const auto&  z     = a[j / 2u];
            const double got   = static_cast<double>(j % 2u == 0u ? z.re : z.im) * std::ldexp(1.0, e);
            EXPECT_NEAR(got, want, 1e-5) << j;
        }
    }

#if CATENAE_TEST_OWN_FFT_F32 && CATENAE_TEST_OWN_FFT_F64
    // @relation(CAT-FFT-001, scope=function)
    TEST(fft_floor, FloatTracksDouble) {
        constexpr std::size_t n  = 512;
        const auto            xf = noise<float>(n, 3u);
        const auto            xd = noise<double>(n, 3u);
        auto                  af = frame_of(xf);
        auto                  ad = frame_of(xd);
        catenae::fft_plan<float>::of<n>().forward(catenae::span<catenae::complex<float>>(af.data(), af.size()));
        catenae::fft_plan<double>::of<n>().forward(catenae::span<catenae::complex<double>>(ad.data(), ad.size()));
        const double err = relative_error(af, ad, af.size());
        std::printf("[ floor ] float vs double N=512 forward %.3g\n", err);
        EXPECT_LT(err, 2.25e-7);
    }

#endif

#if CATENAE_TEST_MAX_FFT_N > 65536 && CATENAE_TEST_OWN_FFT_F32 && CATENAE_TEST_OWN_FFT_F64
    // @relation(CAT-FFT-001, scope=function)
    TEST(fft_floor, LongLengthsTrackTheDftAndDouble) {
        // 2^17 to 2^20, plans made at run time; hosted legs only (CATENAE_TEST_MAX_FFT_N).
        for (std::size_t n = 131072; n <= max_n; n *= 2u) {
            const auto xf = noise<float>(n, 3u);
            const auto xd = noise<double>(n, 3u);
            auto       af = frame_of(xf);
            auto       ad = frame_of(xd);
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
            // The floors measured on x86-64 (GCC 13 and Clang 18, the same bits), pinned at twice.
            EXPECT_LT(float_err, 3.2e-7) << n;
            EXPECT_LT(double_err, 6.7e-16) << n;
        }
    }
#endif

    /// The forward's N/2 + 1 bins, then the inverse's N/2 entries, of the fixed input.
    template <typename T>
    std::uint64_t fingerprint(std::size_t n) {
        return catenae_test::fft_fingerprint(plan_of<T>(n).plan, pins::seed);
    }

    // @relation(CAT-FFT-003, scope=function)
    TYPED_TEST(fft_formats, OutputBitsAreThePins) {
        using sample           = TypeParam;
        const std::uint64_t* p = std::is_same<sample, float>::value ? pins::float_pins : pins::double_pins;
        std::size_t          i = 0;
        for (std::size_t n = 4; n <= max_n; n *= 2u, ++i) {
            const std::uint64_t got = fingerprint<sample>(n);
            // Plain unsigned: newlib's printf on the bare-metal legs parses neither %zu nor PRIx64.
            std::printf("[ fingerprint ] %s N=%u 0x%08x%08x\n", std::is_same<sample, float>::value ? "float" : "double",
                        static_cast<unsigned>(n), static_cast<unsigned>(got >> 32u),
                        static_cast<unsigned>(got & 0xffffffffu));
            EXPECT_EQ(got, p[i]) << n;
        }
        EXPECT_GE(i, 11u) << "the sweep reaches N = 4096 on every leg";
        EXPECT_TRUE(max_n < 1048576u || i == 19u) << "the hosted sweep reaches N = 2^20";
    }

#if CATENAE_TEST_OWN_FFT_F32
    // @relation(CAT-FFT-004, scope=function)
    TEST(fft_lengths, MakeTakes4To2Pow20AndTheTables4To65536) {
        static_assert(catenae::fft_min_size == 4u && catenae::fft_max_size == 1048576u, "");
        static_assert(catenae::fft_max_table_size == 65536u, "");
        static_assert(catenae::fft_supports(4) && catenae::fft_supports(65536) && catenae::fft_supports(1048576), "");
        static_assert(!catenae::fft_supports(0) && !catenae::fft_supports(2) && !catenae::fft_supports(3), "");
        static_assert(!catenae::fft_supports(12) && !catenae::fft_supports(2097152) && !catenae::fft_supports(65535),
                      "");
        static_assert(catenae::fft_has_tables(4) && catenae::fft_has_tables(65536), "");
        static_assert(!catenae::fft_has_tables(131072) && !catenae::fft_has_tables(12), "");
        static_assert(catenae::fft_bins(512) == 257u, "");
        std::vector<float> storage(catenae::fft_workspace_size<float>(1024));
        for (const std::size_t n : {0u, 1u, 2u, 3u, 6u, 12u, 100u, 2097152u}) {
            const auto made = catenae::fft_plan<float>::from_spec(catenae::fft_spec{n},
                                                                  catenae::span<float>(storage.data(), storage.size()));
            ASSERT_FALSE(made.has_value()) << n;
            EXPECT_EQ(made.error(), catenae::status::out_of_range) << n;
        }
        const auto small = catenae::fft_plan<float>::from_spec(
            catenae::fft_spec{1024},
            catenae::span<float>(storage.data(), catenae::fft_workspace_size<float>(1024) - 1u));
        ASSERT_FALSE(small.has_value());
        EXPECT_EQ(small.error(), catenae::status::size_mismatch);
        // Above the tables, from_spec() still builds a plan, given room.
        const auto big = catenae::fft_plan<float>::from_spec(catenae::fft_spec{131072},
                                                             catenae::span<float>(storage.data(), storage.size()));
        ASSERT_FALSE(big.has_value());
        EXPECT_EQ(big.error(), catenae::status::size_mismatch);
#if CATENAE_TEST_MAX_FFT_N >= 1048576
        std::vector<float> room(catenae::fft_workspace_size<float>(1048576));
        const auto         top = catenae::fft_plan<float>::from_spec(catenae::fft_spec{1048576},
                                                                     catenae::span<float>(room.data(), room.size()));
        ASSERT_TRUE(top.has_value());
        EXPECT_EQ(top->size(), 1048576u);
#endif
    }
#endif

    // @relation(CAT-FFT-005, scope=function)
    TYPED_TEST(fft_formats, APlanMadeAtRunTimeHoldsTheConstantTables) {
        using sample = TypeParam;
        for (std::size_t n = 4; n <= max_n && n <= catenae::fft_max_table_size; n *= 2u) {
            std::vector<sample> storage(catenae::fft_workspace_size<sample>(n));
            const auto          made = catenae::fft_plan<sample>::from_spec(
                catenae::fft_spec{n}, catenae::span<sample>(storage.data(), storage.size()));
            ASSERT_TRUE(made.has_value()) << n;
            EXPECT_EQ(made->size(), n);
            // The tables, bit for bit: the run-time plan's transform is the constant plan's.
            const auto x = noise<sample>(n, 5u);
            auto       a = frame_of(x);
            auto       b = frame_of(x);
            made->forward(catenae::span<catenae::complex<sample>>(a.data(), a.size()));
            plan_of<sample>(n).plan.forward(catenae::span<catenae::complex<sample>>(b.data(), b.size()));
            EXPECT_EQ(std::memcmp(a.data(), b.data(), a.size() * sizeof a[0]), 0) << n;
        }
        // And the table values themselves, at one length with every kind of table (from 256: the
        // post-pass's, the fused pass's and the run-time kernel's).
        constexpr std::size_t checked = max_constant < 1024u ? 256u : 1024u;
        std::vector<sample>   storage(catenae::fft_workspace_size<sample>(checked));
        ASSERT_TRUE(catenae::fft_plan<sample>::from_spec(catenae::fft_spec{checked},
                                                         catenae::span<sample>(storage.data(), storage.size()))
                        .has_value());
        const auto& constant = catenae::fft_tables<sample, checked>::values;
        ASSERT_EQ(constant.size(), storage.size());
        EXPECT_EQ(std::memcmp(constant.data(), storage.data(), storage.size() * sizeof(sample)), 0);
    }

#if CATENAE_TEST_OWN_FFT_F32
    // @relation(CAT-FFT-006, scope=function)
    TEST(fft_plan, IsATriviallyCopyableConstant) {
        static_assert(std::is_trivially_copyable<catenae::fft_plan<float>>::value, "");
        static_assert(std::is_trivially_copyable<catenae::fft_plan<double>>::value, "");
        constexpr auto plan = catenae::fft_plan<float>::of<256>();
        static_assert(plan.size() == 256u, "");
        // Two frames through one plan, interleaved call by call, give what each gives alone.
        const auto x = noise<float>(256, 9u);
        const auto y = noise<float>(256, 10u);
        auto       a = frame_of(x);
        auto       b = frame_of(y);
        auto       c = frame_of(x);
        plan.forward(catenae::span<catenae::complex<float>>(a.data(), a.size()));
        plan.forward(catenae::span<catenae::complex<float>>(b.data(), b.size()));
        const auto copy = plan;
        copy.forward(catenae::span<catenae::complex<float>>(c.data(), c.size()));
        EXPECT_EQ(std::memcmp(a.data(), c.data(), a.size() * sizeof a[0]), 0);
    }
#endif

    // @relation(CAT-FFT-007, scope=function)
    TEST(fft_formats_fixed, TheForwardsGrowthIsAConstantOfTheLength) {
        static_assert(catenae::fft_forward_exponent<float>(512) == 0, "");
        static_assert(catenae::fft_forward_exponent<double>(65536) == 0, "");
        static_assert(catenae::fft_forward_exponent<catenae::q15>(512) == 9, "");
        static_assert(catenae::fft_forward_exponent<catenae::q31>(512) == 10, "");
        static_assert(catenae::fft_forward_exponent<catenae::q15>(4) == 2, "");
        static_assert(catenae::fft_forward_exponent<catenae::q31>(65536) == 17, "");
        SUCCEED();
    }

    // @relation(CAT-FFT-008, scope=function)
    TYPED_TEST(fft_formats, AFixedPlanTakesFramesOfStaticExtent) {
        using sample                = TypeParam;
        using cx                    = catenae::complex<sample>;
        constexpr std::size_t n     = 256;
        constexpr auto        fixed = catenae::fft_plan<sample>::template of<n>();
        static_assert(decltype(fixed)::size() == n && decltype(fixed)::bins == n / 2u + 1u, "");
        const auto x = noise<sample>(n, 21u);
        // The same bits through a std::array, an array, a static span and the plan for any length.
        const auto                  v = frame_of(x);
        std::array<cx, n / 2u + 1u> by_array{};
        cx                          by_c_array[n / 2u + 1u]{};
        std::array<cx, n / 2u + 1u> by_span{};
        std::vector<cx>             by_plan(v);
        for (std::size_t i = 0; i < v.size(); ++i) {
            by_array[i]   = v[i];
            by_c_array[i] = v[i];
            by_span[i]    = v[i];
        }
        fixed.forward(by_array);
        fixed.forward(by_c_array);
        fixed.forward(catenae::span<cx, n / 2u + 1u>(by_span));
        const catenae::fft_plan<sample> any(fixed);
        EXPECT_EQ(any.size(), n);
        any.forward(catenae::span<cx>(by_plan.data(), by_plan.size()));
        EXPECT_EQ(std::memcmp(by_array.data(), by_plan.data(), sizeof by_array), 0);
        EXPECT_EQ(std::memcmp(by_c_array, by_plan.data(), sizeof by_c_array), 0);
        EXPECT_EQ(std::memcmp(by_span.data(), by_plan.data(), sizeof by_span), 0);
        EXPECT_EQ(fixed.inverse(by_array), 1);
        EXPECT_EQ(any.inverse(catenae::span<cx>(by_plan.data(), by_plan.size())), 1);
        EXPECT_EQ(std::memcmp(by_array.data(), by_plan.data(), sizeof by_array), 0);
    }

    // @relation(CAT-FFT-009, scope=function)
    TYPED_TEST(fft_formats, AFrameOfAnotherSizeFailsTheBoundaryCheck) {
        using sample = TypeParam;
        using cx     = catenae::complex<sample>;
        std::vector<cx>       frame(130, cx{sample(1), sample(2)});
        const std::vector<cx> before = frame;
        const auto            plan   = catenae::fft_plan<sample>(catenae::fft_plan<sample>::template of<256>());
        // 129 bins is right for 256; one short and one over are not, and nothing is written.
        CATENAE_EXPECT_CHECK(catenae::check::fft_frame_size, plan.forward(catenae::span<cx>(frame.data(), 128)));
        CATENAE_EXPECT_CHECK(catenae::check::fft_frame_size, plan.forward(catenae::span<cx>(frame.data(), 130)));
        CATENAE_EXPECT_CHECK(catenae::check::fft_frame_size,
                             static_cast<void>(plan.inverse(catenae::span<cx>(frame.data(), 128))));
        EXPECT_EQ(std::memcmp(frame.data(), before.data(), frame.size() * sizeof(cx)), 0);
        // The fixed plan given a dynamic span checks it the same way, and a plan made at run time too.
        constexpr auto fixed = catenae::fft_plan<sample>::template of<256>();
        CATENAE_EXPECT_CHECK(catenae::check::fft_frame_size, fixed.forward(catenae::span<cx>(frame.data(), 130)));
        std::vector<sample> storage(catenae::fft_workspace_size<sample>(256));
        const auto          made = catenae::fft_plan<sample>::from_spec(catenae::fft_spec{256},
                                                                        catenae::span<sample>(storage.data(), storage.size()));
        ASSERT_TRUE(made.has_value());
        CATENAE_EXPECT_CHECK(catenae::check::fft_frame_size, made->forward(catenae::span<cx>(frame.data(), 1)));
        CATENAE_EXPECT_NO_CHECK(made->forward(catenae::span<cx>(frame.data(), 129)));
    }

#endif

    // On every engine, a back end's plans among them.
    // @relation(CAT-FFT-014, scope=function)
    TEST(fft_plan, HoldsAViewWhereItsLengthIsKnownWhenItRuns) {
        using catenae::holds_view;
        static_assert(holds_view<catenae::fft_plan<float>>::value && holds_view<catenae::fft_plan<double>>::value
                          && holds_view<catenae::fft_plan<catenae::q15>>::value
                          && holds_view<const catenae::fft_plan<catenae::q31>>::value,
                      "its tables may be a caller's");
        static_assert(!holds_view<catenae::fft_fixed_plan<float, 256>>::value
                          && !holds_view<catenae::fft_fixed_plan<catenae::q15, 256>>::value,
                      "a plan of a constant length holds nothing");
    }

} // namespace
