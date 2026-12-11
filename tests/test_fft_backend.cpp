/// @file test_fft_backend.cpp
/// @brief The FFT back ends' parity battery (D28, PLAN.md 7.2): each format this build gives
/// CMSIS-DSP or vDSP re-presents the own engines' contract (include/catenae/fft.h) within its
/// stated tolerance of the double engine.
//
// Copyright 2026 Timothy Place
//
// The own engines' bits are pinned by tests/test_fft.cpp and tests/test_fft_fixed.cpp, which run
// only the formats a build leaves to them (catenae_test/fft_engines.h); a back end's bits are its
// own and are not pinned. What a back end owes is the rest of the contract: the packing, the
// exp(-i) forward and its growth, the inverse's exponent and its exp(+i) sum, the boundary checks,
// a range from_spec() states, plans that are constants and scratch that is scratch, and a distance
// from the double engine stated as a number per back end and measured on the leg that runs it.
// The golden spectrum is the own double engine's where this build has one (the CMSIS-DSP legs),
// and otherwise (the vDSP leg, whose double is vDSP's) a radix-2 transform in long double here.
//
// vDSP dispatches on the alignment of its buffers, and its two kernels are not equally accurate:
// TheScratchsPlaceDoesNotMoveTheBits and AnOnBinTonesEmptyBinsTrackTheDouble are DspTap's gates for
// it (tests/test_fft_backend.cpp there, tap/MuTap#31), run here on every back end.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/fft.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/fft_engines.h"

#define CATENAE_TEST_BACKEND_F32 (CATENAE_FFT_F32 == CATENAE_FFT_CMSIS || CATENAE_FFT_F32 == CATENAE_FFT_VDSP)
#define CATENAE_TEST_BACKEND_F64 (CATENAE_FFT_F64 == CATENAE_FFT_VDSP)
#define CATENAE_TEST_BACKEND_Q15 (CATENAE_FFT_Q15 == CATENAE_FFT_CMSIS)
#define CATENAE_TEST_BACKEND_Q31 (CATENAE_FFT_Q31 == CATENAE_FFT_CMSIS)

namespace {

#if CATENAE_TEST_BACKEND_F32 || CATENAE_TEST_BACKEND_F64 || CATENAE_TEST_BACKEND_Q15 || CATENAE_TEST_BACKEND_Q31
#ifndef CATENAE_TEST_MAX_FFT_N
#define CATENAE_TEST_MAX_FFT_N 1048576
#endif
    constexpr std::size_t max_n = CATENAE_TEST_MAX_FFT_N;

    using cxd = catenae::complex<double>;

    /// xorshift32.
    std::uint32_t next(std::uint32_t& s) noexcept {
        s ^= s << 13u;
        s ^= s >> 17u;
        s ^= s << 5u;
        return s;
    }

    /// The samples as a forward reads them: N/2 + 1 entries, {x[2n], x[2n + 1]} in the first N/2.
    template <typename T>
    std::vector<catenae::complex<T>> frame_of(const std::vector<T>& x) {
        std::vector<catenae::complex<T>> a(x.size() / 2u + 1u);
        for (std::size_t i = 0; i < x.size() / 2u; ++i) {
            a[i] = {x[2u * i], x[2u * i + 1u]};
        }
        return a;
    }

    /// A plan of length n made at run time: a back end's holds no tables, so it needs no workspace.
    template <typename S>
    catenae::fft_plan<S> plan_of(std::size_t n) {
        static_assert(catenae::fft_workspace_size<S>(1024) == 0u, "a back end's plan holds no tables");
        const auto made = catenae::fft_plan<S>::from_spec(catenae::fft_spec{n}, catenae::span<catenae::storage_t<S>>());
        EXPECT_TRUE(made.has_value()) << n;
        return made.has_value() ? *made : catenae::fft_plan<S>(catenae::fft_plan<S>::template of<1024>());
    }

    template <typename S>
    using scratch_t = typename catenae::fft_plan<S>::scratch_type;

    /// The forward of `frame` through scratch of its own.
    template <typename S>
    void forward(const catenae::fft_plan<S>& plan, std::vector<catenae::complex<catenae::storage_t<S>>>& frame) {
        std::vector<scratch_t<S>> scratch(catenae::fft_scratch_size<S>(plan.size()));
        plan.forward(catenae::span<catenae::complex<catenae::storage_t<S>>>(frame.data(), frame.size()),
                     catenae::span<scratch_t<S>>(scratch.data(), scratch.size()));
    }

    /// The inverse of `frame` through scratch of its own. @return its exponent.
    template <typename S>
    int inverse(const catenae::fft_plan<S>& plan, std::vector<catenae::complex<catenae::storage_t<S>>>& frame) {
        std::vector<scratch_t<S>> scratch(catenae::fft_scratch_size<S>(plan.size()));
        return plan.inverse(catenae::span<catenae::complex<catenae::storage_t<S>>>(frame.data(), frame.size()),
                            catenae::span<scratch_t<S>>(scratch.data(), scratch.size()));
    }

#if !CATENAE_TEST_OWN_FFT_F64
    /// A complex radix-2 transform of length n in long double, in place: sign -1 is exp(-i).
    void reference_transform(std::vector<long double>& re, std::vector<long double>& im, int sign) {
        const std::size_t n = re.size();
        for (std::size_t i = 1, j = 0; i < n; ++i) {
            std::size_t bit = n >> 1u;
            for (; (j & bit) != 0u; bit >>= 1u) {
                j ^= bit;
            }
            j ^= bit;
            if (i < j) {
                std::swap(re[i], re[j]);
                std::swap(im[i], im[j]);
            }
        }
        const long double two_pi = 6.283185307179586476925286766559L;
        for (std::size_t len = 2; len <= n; len *= 2u) {
            for (std::size_t k = 0; k < len / 2u; ++k) {
                // The exact angle of k / len, so every twiddle is its correctly rounded value.
                const long double angle = two_pi * static_cast<long double>(k) / static_cast<long double>(len);
                const long double wr    = std::cos(angle);
                const long double wi    = static_cast<long double>(sign) * std::sin(angle);
                for (std::size_t at = k; at < n; at += len) {
                    const std::size_t b  = at + len / 2u;
                    const long double tr = re[b] * wr - im[b] * wi;
                    const long double ti = re[b] * wi + im[b] * wr;
                    re[b]                = re[at] - tr;
                    im[b]                = im[at] - ti;
                    re[at] += tr;
                    im[at] += ti;
                }
            }
        }
    }
#endif

    /// The golden forward of real x: N/2 + 1 bins, exp(-i), unnormalized.
    std::vector<cxd> golden_forward(const std::vector<double>& x) {
        const std::size_t n = x.size();
#if CATENAE_TEST_OWN_FFT_F64
        std::vector<double> storage(catenae::fft_workspace_size<double>(n));
        const auto          plan = catenae::fft_plan<double>::from_spec(catenae::fft_spec{n},
                                                                        catenae::span<double>(storage.data(), storage.size()));
        EXPECT_TRUE(plan.has_value()) << n;
        auto a = frame_of(x);
        plan->forward(catenae::span<cxd>(a.data(), a.size()));
        return a;
#else
        std::vector<long double> re(x.begin(), x.end());
        std::vector<long double> im(n, 0.0L);
        reference_transform(re, im, -1);
        std::vector<cxd> a(n / 2u + 1u);
        for (std::size_t k = 0; k <= n / 2u; ++k) {
            a[k] = {static_cast<double>(re[k]), static_cast<double>(im[k])};
        }
        a[0].im      = 0.0;
        a[n / 2u].im = 0.0;
        return a;
#endif
    }

    /// The golden sum X[k] exp(+i 2 pi k n / N) over the full spectrum of the N/2 + 1 bins, as
    /// N/2 entries {sum at 2n, sum at 2n + 1}.
    std::vector<cxd> golden_sum(const std::vector<cxd>& bins) {
        const std::size_t n = 2u * (bins.size() - 1u);
#if CATENAE_TEST_OWN_FFT_F64
        std::vector<double> storage(catenae::fft_workspace_size<double>(n));
        const auto          plan = catenae::fft_plan<double>::from_spec(catenae::fft_spec{n},
                                                                        catenae::span<double>(storage.data(), storage.size()));
        EXPECT_TRUE(plan.has_value()) << n;
        std::vector<cxd> a = bins;
        const int        e = plan->inverse(catenae::span<cxd>(a.data(), a.size()));
        for (cxd& v : a) {
            v = {std::ldexp(v.re, e), std::ldexp(v.im, e)};
        }
        a.resize(n / 2u);
        return a;
#else
        std::vector<long double> re(n);
        std::vector<long double> im(n);
        for (std::size_t k = 0; k < n; ++k) {
            const cxd b = k <= n / 2u ? bins[k] : cxd{bins[n - k].re, -bins[n - k].im};
            re[k]       = static_cast<long double>(b.re);
            im[k]       = k == 0u || k == n / 2u ? 0.0L : static_cast<long double>(b.im);
        }
        reference_transform(re, im, +1);
        std::vector<cxd> a(n / 2u);
        for (std::size_t i = 0; i < n / 2u; ++i) {
            a[i] = {static_cast<double>(re[2u * i]), static_cast<double>(re[2u * i + 1u])};
        }
        return a;
#endif
    }
#endif

    // ---- the floating formats: CMSIS-DSP's float, vDSP's float and double ----

#if CATENAE_TEST_BACKEND_F32 || CATENAE_TEST_BACKEND_F64
    /// Fixed input: 24-bit integers from xorshift32 scaled by 2^-23, exact in either format.
    template <typename T>
    std::vector<T> noise(std::size_t n, std::uint32_t seed) {
        std::vector<T> x(n);
        std::uint32_t  s = seed;
        for (T& v : x) {
            v = static_cast<T>(static_cast<std::int32_t>(next(s)) / 256) * static_cast<T>(0x1p-23);
        }
        return x;
    }

    template <typename T>
    std::vector<double> widened(const std::vector<T>& x) {
        return std::vector<double>(x.begin(), x.end());
    }

    /// The largest distance of a's values from b's over the first count entries, over the largest
    /// of b's: DspTap's peak-normalized measure.
    template <typename T>
    double peak_relative(const std::vector<catenae::complex<T>>& a, const std::vector<cxd>& b, std::size_t count) {
        double peak  = 0.0;
        double worst = 0.0;
        for (std::size_t k = 0; k < count; ++k) {
            peak  = std::fmax(peak, std::fmax(std::fabs(b[k].re), std::fabs(b[k].im)));
            worst = std::fmax(worst, std::fmax(std::fabs(static_cast<double>(a[k].re) - b[k].re),
                                               std::fabs(static_cast<double>(a[k].im) - b[k].im)));
        }
        return worst / peak;
    }

    template <typename T>
    const char* name_of() {
        return std::is_same<T, float>::value ? "float" : "double";
    }

    /// The tolerances of this build's back ends: peak-normalized on a forward's and an inverse's
    /// values, absolute on the round trip's samples (inputs within 1), and the median on an on-bin
    /// tone, DspTap's gate, at 1e-5 for every float engine.
    template <typename T>
    struct tolerance;
#if CATENAE_FFT_F32 == CATENAE_FFT_CMSIS
    // The M55's Helium build measures at most 1.59e-7 forward, 1.65e-7 inverse and 3.58e-7 on the
    // round trip, and an on-bin tone's median 1.91e-7, from 32 to 4096; each bound is twice it.
    template <>
    struct tolerance<float> {
        static constexpr double forward    = 3.2e-7;
        static constexpr double inverse    = 3.3e-7;
        static constexpr double round_trip = 7.2e-7;
        static constexpr double tonal      = 1e-5;
    };
#else
    // vDSP: DspTap's band, 5e-6 of the peak, about 25 times what it measured at 512 and 2048 on
    // Apple Silicon, and its 2e-5 on the round trip. Here it measures at most 2.31e-7 forward,
    // 1.47e-7 inverse and 4.77e-7 on the round trip, and an on-bin tone's median 1.86e-7, over
    // the lengths each test takes (CI run 46282687831).
    template <>
    struct tolerance<float> {
        static constexpr double forward    = 5e-6;
        static constexpr double inverse    = 5e-6;
        static constexpr double round_trip = 2e-5;
        static constexpr double tonal      = 1e-5;
    };
#endif
    // vDSP, the one double back end, on Apple Silicon, where the reference's long double is
    // double: at most 9.84e-16 forward, 5.49e-16 inverse and 1.11e-15 on the round trip, and an
    // on-bin tone's median 1.03e-15 (CI run 46282687831); each bound is twice it. Accelerate is
    // the runner's, not pinned: a macOS that moves these is a measurement to record.
    template <>
    struct tolerance<double> {
        static constexpr double forward    = 2e-15;
        static constexpr double inverse    = 1.1e-15;
        static constexpr double round_trip = 2.2e-15;
        static constexpr double tonal      = 2.1e-15;
    };

    template <typename T>
    class fft_backend : public ::testing::Test {};
#if CATENAE_TEST_BACKEND_F32 && CATENAE_TEST_BACKEND_F64
    using floating = ::testing::Types<float, double>;
#elif CATENAE_TEST_BACKEND_F32
    using floating = ::testing::Types<float>;
#else
    using floating = ::testing::Types<double>;
#endif
    TYPED_TEST_SUITE(fft_backend, floating, );

    // On a back end: every length from_spec() takes transforms to
    // the double engine's spectrum within the back end's tolerance, its DC and Nyquist bins real.
    // @relation(CAT-FFT-001, CAT-FFT-004, scope=function)
    TYPED_TEST(fft_backend, ForwardIsTheDoubleEnginesWithinItsTolerance) {
        using sample      = TypeParam;
        std::size_t swept = 0;
        for (std::size_t n = 4; n <= max_n; n *= 2u) {
            if (!catenae::fft_accepts<sample>(n)) {
                continue;
            }
            const auto x = noise<sample>(n, 7u);
            auto       a = frame_of(x);
            forward<sample>(plan_of<sample>(n), a);
            const double err = peak_relative(a, golden_forward(widened(x)), a.size());
            std::printf("[ parity ] %s N=%u forward %.3g of the peak\n", name_of<sample>(), static_cast<unsigned>(n),
                        err);
            EXPECT_LT(err, tolerance<sample>::forward) << n;
            EXPECT_EQ(std::fpclassify(a[0].im), FP_ZERO) << n;
            EXPECT_EQ(std::fpclassify(a[n / 2u].im), FP_ZERO) << n;
            ++swept;
        }
        EXPECT_GE(swept, 8u) << "the sweep covers the back end's range to the battery's longest";
    }

    // On a back end: the forward is exp(-i).
    // @relation(CAT-FFT-001, scope=function)
    TYPED_TEST(fft_backend, ATonesBinsAreWhereExpMinusPutsThem) {
        using sample            = TypeParam;
        constexpr std::size_t n = 64;
        // x[j] = sin(2 pi 5 j / 64): X[5] = -i N/2 under exp(-i), +i N/2 under exp(+i).
        std::vector<sample> x(n);
        for (std::size_t j = 0; j < n; ++j) {
            x[j] = static_cast<sample>(std::sin(6.283185307179586 * 5.0 * static_cast<double>(j) / 64.0));
        }
        auto a = frame_of(x);
        forward<sample>(catenae::fft_plan<sample>(catenae::fft_plan<sample>::template of<n>()), a);
        EXPECT_NEAR(static_cast<double>(a[5].im), -32.0, 1e-4);
        EXPECT_NEAR(static_cast<double>(a[5].re), 0.0, 1e-4);
        for (std::size_t k = 0; k <= n / 2u; ++k) {
            if (k != 5u) {
                EXPECT_NEAR(static_cast<double>(a[k].re), 0.0, 1e-4) << k;
                EXPECT_NEAR(static_cast<double>(a[k].im), 0.0, 1e-4) << k;
            }
        }
    }

    // On a back end: the inverse returns 1, and a forward then an inverse
    // gives (N/2) x.
    // @relation(CAT-FFT-002, scope=function)
    TYPED_TEST(fft_backend, InverseReturnsOneAndRoundTrips) {
        using sample = TypeParam;
        for (std::size_t n = 4; n <= max_n; n *= 2u) {
            if (!catenae::fft_accepts<sample>(n)) {
                continue;
            }
            const auto x    = noise<sample>(n, 11u);
            auto       a    = frame_of(x);
            const auto plan = plan_of<sample>(n);
            forward<sample>(plan, a);
            const int e = inverse<sample>(plan, a);
            ASSERT_EQ(e, 1) << n;
            const double scale = std::ldexp(1.0, e) / static_cast<double>(n);
            double       worst = 0.0;
            for (std::size_t i = 0; i < n / 2u; ++i) {
                worst =
                    std::fmax(worst, std::fabs(static_cast<double>(a[i].re) * scale - static_cast<double>(x[2u * i])));
                worst = std::fmax(
                    worst, std::fabs(static_cast<double>(a[i].im) * scale - static_cast<double>(x[2u * i + 1u])));
            }
            std::printf("[ parity ] %s N=%u round trip %.3g\n", name_of<sample>(), static_cast<unsigned>(n), worst);
            EXPECT_LT(worst, tolerance<sample>::round_trip) << n;
        }
    }

    // On a back end: the inverse is the unnormalized exp(+i) sum.
    // @relation(CAT-FFT-002, scope=function)
    TYPED_TEST(fft_backend, InverseIsTheUnnormalizedExpPlusSum) {
        using sample            = TypeParam;
        constexpr std::size_t n = 32;
        // One bin: X[3] = 1 - 2i (and its conjugate at 29, implied). The inverse is
        // 2 Re((1 - 2i) exp(+i 2 pi 3 j / 32)) = 2 cos(theta) + 4 sin(theta).
        std::vector<catenae::complex<sample>> a(n / 2u + 1u, catenae::complex<sample>{sample(0), sample(0)});
        a[3]        = {sample(1), sample(-2)};
        const int e = inverse<sample>(catenae::fft_plan<sample>(catenae::fft_plan<sample>::template of<n>()), a);
        for (std::size_t j = 0; j < n; ++j) {
            const double theta = 6.283185307179586 * 3.0 * static_cast<double>(j) / 32.0;
            const double want  = 2.0 * std::cos(theta) + 4.0 * std::sin(theta);
            const auto&  z     = a[j / 2u];
            const double got   = static_cast<double>(j % 2u == 0u ? z.re : z.im) * std::ldexp(1.0, e);
            EXPECT_NEAR(got, want, 1e-5) << j;
        }
        // And a full spectrum against the double engine's sum.
        for (std::size_t m = 32; m <= max_n && m <= 4096u; m *= 2u) {
            if (!catenae::fft_accepts<sample>(m)) {
                continue;
            }
            std::vector<cxd>                      bins(m / 2u + 1u);
            std::vector<catenae::complex<sample>> b(m / 2u + 1u);
            std::uint32_t                         s = 3u;
            for (std::size_t k = 0; k <= m / 2u; ++k) {
                const auto re =
                    static_cast<sample>(static_cast<std::int32_t>(next(s)) / 256) * static_cast<sample>(0x1p-23);
                const auto im = k == 0u || k == m / 2u ? sample(0)
                                                       : static_cast<sample>(static_cast<std::int32_t>(next(s)) / 256)
                                                             * static_cast<sample>(0x1p-23);
                b[k]          = {re, im};
                bins[k]       = {static_cast<double>(re), static_cast<double>(im)};
            }
            const int        eb   = inverse<sample>(plan_of<sample>(m), b);
            const auto       want = golden_sum(bins);
            std::vector<cxd> got(m / 2u);
            for (std::size_t i = 0; i < m / 2u; ++i) {
                got[i] = {std::ldexp(static_cast<double>(b[i].re), eb), std::ldexp(static_cast<double>(b[i].im), eb)};
            }
            const double err = peak_relative(got, want, want.size());
            std::printf("[ parity ] %s N=%u inverse %.3g of the peak\n", name_of<sample>(), static_cast<unsigned>(m),
                        err);
            EXPECT_LT(err, tolerance<sample>::inverse) << m;
        }
    }

    // CAT-FFT-003's premise on a back end: the transform is a function of its input
    // alone, wherever its scratch lies and whatever the scratch held (DspTap's alignment gate).
    // @relation(CAT-FFT-003, scope=function)
    TYPED_TEST(fft_backend, TheScratchsPlaceDoesNotMoveTheBits) {
        using sample = TypeParam;
        using cx     = catenae::complex<sample>;
        for (const std::size_t n : {std::size_t{512}, std::size_t{2048}, std::size_t{4096}}) {
            if (n > max_n || !catenae::fft_accepts<sample>(n)) {
                continue;
            }
            const auto                     plan = plan_of<sample>(n);
            const std::size_t              size = catenae::fft_scratch_size<sample>(n);
            const auto                     x    = noise<sample>(n, 0x9E3779B9u);
            std::vector<scratch_t<sample>> room(size + 16u);
            std::vector<cx>                first;
            std::vector<cx>                first_back;
            for (std::size_t at = 0; at < 16u; ++at) {
                // Whatever the scratch held before, a different pattern each place.
                for (std::size_t i = 0; i < room.size(); ++i) {
                    room[i] = {static_cast<sample>(1e30) * static_cast<sample>(at + 1u),
                               -static_cast<sample>(i) - static_cast<sample>(at)};
                }
                auto a = frame_of(x);
                plan.forward(catenae::span<cx>(a.data(), a.size()),
                             catenae::span<scratch_t<sample>>(room.data() + at, size));
                auto back = a;
                static_cast<void>(plan.inverse(catenae::span<cx>(back.data(), back.size()),
                                               catenae::span<scratch_t<sample>>(room.data() + at, size)));
                if (at == 0u) {
                    first      = a;
                    first_back = back;
                    continue;
                }
                ASSERT_EQ(std::memcmp(a.data(), first.data(), a.size() * sizeof(cx)), 0)
                    << "N=" << n << ": the forward through scratch at entry " << at << " is not the forward at 0";
                ASSERT_EQ(std::memcmp(back.data(), first_back.data(), (n / 2u) * sizeof(cx)), 0)
                    << "N=" << n << ": the inverse through scratch at entry " << at << " is not the inverse at 0";
            }
        }
    }

    // On a back end, on the material that tells vDSP's two kernels apart: an
    // on-bin tone's numerically empty bins track the double engine's (DspTap's tonal gate: the
    // median per-value distance, measured near 1e-7 on a good float engine and 0.65 on the bad).
    // @relation(CAT-FFT-001, scope=function)
    TYPED_TEST(fft_backend, AnOnBinTonesEmptyBinsTrackTheDouble) {
        using sample = TypeParam;
        for (const std::size_t n : {std::size_t{512}, std::size_t{2048}, std::size_t{4096}}) {
            if (n > max_n || !catenae::fft_accepts<sample>(n)) {
                continue;
            }
            std::vector<sample> x(n);
            for (std::size_t i = 0; i < n; ++i) {
                x[i] = static_cast<sample>(0.5
                                           * std::sin(6.283185307179586 * static_cast<double>(n / 16u)
                                                      * static_cast<double>(i) / static_cast<double>(n)));
            }
            auto a = frame_of(x);
            forward<sample>(plan_of<sample>(n), a);
            const auto          want = golden_forward(widened(x));
            std::vector<double> rel;
            for (std::size_t k = 0; k <= n / 2u; ++k) {
                for (int part = 0; part < 2; ++part) {
                    const double w = part == 0 ? want[k].re : want[k].im;
                    const double g = static_cast<double>(part == 0 ? a[k].re : a[k].im);
                    rel.push_back(std::fabs(w) > 0.0 ? std::fabs(g - w) / std::fabs(w) : 0.0);
                }
            }
            std::sort(rel.begin(), rel.end());
            const double median = rel[rel.size() / 2u];
            std::printf("[ parity ] %s N=%u on-bin tone, median %.3g\n", name_of<sample>(), static_cast<unsigned>(n),
                        median);
            EXPECT_LT(median, tolerance<sample>::tonal) << n;
        }
    }

    // On a back end: from_spec() takes its range and no other, and needs no
    // workspace; fft_scratch_size is the back end's (PLAN.md 7.2).
    // @relation(CAT-FFT-004, scope=function)
    TYPED_TEST(fft_backend, MakeTakesTheBackEndsRange) {
        using sample = TypeParam;
#if CATENAE_FFT_F32 == CATENAE_FFT_CMSIS
        constexpr bool cmsis = std::is_same<sample, float>::value;
#else
        constexpr bool cmsis = false;
#endif
        constexpr std::size_t lo = cmsis ? 32u : 4u;
        constexpr std::size_t hi = cmsis ? 4096u : 65536u;
        static_assert(catenae::fft_accepts<sample>(lo) && catenae::fft_accepts<sample>(hi), "");
        static_assert(!catenae::fft_accepts<sample>(lo / 2u) && !catenae::fft_accepts<sample>(2u * hi), "");
        static_assert(catenae::fft_accepts_constant<sample>(hi), "a back end's constant plans reach its longest");
        static_assert(catenae::fft_table_size<sample>(512) == 0u && catenae::fft_workspace_size<sample>(512) == 0u, "");
        // CMSIS-DSP's float output is N values; vDSP's two halves are N/2 values each and 256 bytes.
        constexpr std::size_t scratch = cmsis ? 256u : 256u + 256u / (2u * sizeof(sample));
        static_assert(catenae::fft_scratch_size<sample>(512) == scratch, "");
        for (const std::size_t n :
             {std::size_t{0}, std::size_t{1}, lo / 2u, std::size_t{3}, std::size_t{12}, 3u * lo, 2u * hi}) {
            const auto made = catenae::fft_plan<sample>::from_spec(catenae::fft_spec{n}, catenae::span<sample>());
            ASSERT_FALSE(made.has_value()) << n;
            EXPECT_EQ(made.error(), catenae::status::out_of_range) << n;
        }
        for (const std::size_t n : {lo, hi}) {
            const auto made = catenae::fft_plan<sample>::from_spec(catenae::fft_spec{n}, catenae::span<sample>());
            ASSERT_TRUE(made.has_value()) << n;
            EXPECT_EQ(made->size(), n);
        }
    }

    // On a back end: a plan is a trivially copyable constant; frames through
    // one plan, interleaved, give what each gives alone, and a constant plan a made one's bits.
    // @relation(CAT-FFT-006, scope=function)
    TYPED_TEST(fft_backend, APlanIsAConstant) {
        using sample = TypeParam;
        using cx     = catenae::complex<sample>;
        static_assert(std::is_trivially_copyable<catenae::fft_plan<sample>>::value, "");
        constexpr auto plan = catenae::fft_plan<sample>::template of<256>();
        static_assert(plan.size() == 256u, "");
        std::array<scratch_t<sample>, catenae::fft_scratch_size<sample>(256)> s{};
        const auto                                                            x = noise<sample>(256, 9u);
        const auto                                                            y = noise<sample>(256, 10u);
        auto                                                                  a = frame_of(x);
        auto                                                                  b = frame_of(y);
        auto                                                                  c = frame_of(x);
        plan.forward(catenae::span<cx>(a.data(), a.size()), catenae::span<scratch_t<sample>>(s));
        plan.forward(catenae::span<cx>(b.data(), b.size()), catenae::span<scratch_t<sample>>(s));
        const catenae::fft_plan<sample> made = plan_of<sample>(256);
        forward<sample>(made, c);
        EXPECT_EQ(std::memcmp(a.data(), c.data(), a.size() * sizeof a[0]), 0);
        // The static-extent forms give the same bits.
        std::array<cx, 129> fixed{};
        for (std::size_t i = 0; i < 128u; ++i) {
            fixed[i] = {x[2u * i], x[2u * i + 1u]};
        }
        plan.forward(fixed, s);
        EXPECT_EQ(std::memcmp(fixed.data(), a.data(), sizeof fixed), 0);
    }

    // On a back end: a frame or scratch of another size fails
    // its boundary check before anything is written.
    // @relation(CAT-FFT-009, CAT-FFT-010, scope=function)
    TYPED_TEST(fft_backend, AFrameOrScratchOfAnotherSizeFailsTheBoundaryCheck) {
        using sample           = TypeParam;
        using cx               = catenae::complex<sample>;
        using sx               = scratch_t<sample>;
        const auto        plan = plan_of<sample>(256);
        const std::size_t size = catenae::fft_scratch_size<sample>(256);
        std::vector<cx>   frame(130, cx{sample(1), sample(2)});
        std::vector<sx>   scratch(size + 1u, sx{sample(3), sample(4)});
        const auto        frame_before   = frame;
        const auto        scratch_before = scratch;
        CATENAE_EXPECT_CHECK(catenae::check::fft_frame_size, plan.forward(catenae::span<cx>(frame.data(), 128),
                                                                          catenae::span<sx>(scratch.data(), size)));
        CATENAE_EXPECT_CHECK(catenae::check::fft_frame_size, plan.forward(catenae::span<cx>(frame.data(), 130),
                                                                          catenae::span<sx>(scratch.data(), size)));
        CATENAE_EXPECT_CHECK(
            catenae::check::fft_scratch_size,
            plan.forward(catenae::span<cx>(frame.data(), 129), catenae::span<sx>(scratch.data(), size - 1u)));
        CATENAE_EXPECT_CHECK(
            catenae::check::fft_scratch_size,
            plan.forward(catenae::span<cx>(frame.data(), 129), catenae::span<sx>(scratch.data(), size + 1u)));
        CATENAE_EXPECT_CHECK(catenae::check::fft_frame_size,
                             static_cast<void>(plan.inverse(catenae::span<cx>(frame.data(), 128),
                                                            catenae::span<sx>(scratch.data(), size))));
        CATENAE_EXPECT_CHECK(catenae::check::fft_scratch_size,
                             static_cast<void>(plan.inverse(catenae::span<cx>(frame.data(), 129),
                                                            catenae::span<sx>(scratch.data(), size - 1u))));
        EXPECT_EQ(std::memcmp(frame.data(), frame_before.data(), frame.size() * sizeof(cx)), 0);
        EXPECT_EQ(std::memcmp(scratch.data(), scratch_before.data(), scratch.size() * sizeof(sx)), 0);
        CATENAE_EXPECT_NO_CHECK(
            plan.forward(catenae::span<cx>(frame.data(), 129), catenae::span<sx>(scratch.data(), size)));
    }
#endif

    // ---- the fixed formats: CMSIS-DSP's q15 and q31 ----

#if CATENAE_TEST_BACKEND_Q15 || CATENAE_TEST_BACKEND_Q31
    using cx16 = catenae::complex<std::int16_t>;
    using cx32 = catenae::complex<std::int32_t>;

    template <typename I>
    std::vector<I> raw_noise(std::size_t n, std::uint32_t seed) {
        std::vector<I> x(n);
        std::uint32_t  s = seed;
        for (I& v : x) {
            v = static_cast<I>(static_cast<std::int32_t>(next(s)) / (sizeof(I) == 2u ? 65536 : 1));
        }
        return x;
    }

    template <typename I>
    double fraction(I v) {
        return std::ldexp(static_cast<double>(v), -(8 * static_cast<int>(sizeof(I)) - 1));
    }

    template <typename I>
    std::vector<double> fractions(const std::vector<I>& x) {
        std::vector<double> d(x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            d[i] = fraction(x[i]);
        }
        return d;
    }

    struct distance {
        double rms;
        double max;
    };

    /// out (raw, in LSB of 2^-frac) against golden (fractions) scaled by 2^-shift.
    template <typename I>
    distance lsb_distance(const std::vector<catenae::complex<I>>& out, const std::vector<cxd>& golden, int frac,
                          int shift, std::size_t count) {
        double sum = 0.0;
        double big = 0.0;
        for (std::size_t k = 0; k < count; ++k) {
            const double dr = static_cast<double>(out[k].re) - std::ldexp(golden[k].re, frac - shift);
            const double di = static_cast<double>(out[k].im) - std::ldexp(golden[k].im, frac - shift);
            sum += dr * dr + di * di;
            big = std::max(big, std::max(std::fabs(dr), std::fabs(di)));
        }
        return {std::sqrt(sum / static_cast<double>(2u * count)), big};
    }

    /// A fixed format's forward against the double engine, at every length from_spec() takes.
    template <typename S>
    void expect_fixed_forward(double rms_bound, double max_bound) {
        using raw           = catenae::storage_t<S>;
        constexpr int bits  = 8 * static_cast<int>(sizeof(raw)) - 1;
        std::size_t   swept = 0;
        for (std::size_t n = 4; n <= max_n; n *= 2u) {
            if (!catenae::fft_accepts<S>(n)) {
                continue;
            }
            const auto x = raw_noise<raw>(n, 11u);
            auto       a = frame_of(x);
            forward<S>(plan_of<S>(n), a);
            EXPECT_EQ(a[0].im, 0) << n;
            EXPECT_EQ(a[n / 2u].im, 0) << n;
            const distance d =
                lsb_distance(a, golden_forward(fractions(x)), bits, catenae::fft_forward_exponent<S>(n), n / 2u + 1u);
            std::printf("[ parity ] %s N=%u forward %.3f LSB rms, %.3f max\n", bits == 15 ? "q15" : "q31",
                        static_cast<unsigned>(n), d.rms, d.max);
            EXPECT_LT(d.rms, rms_bound) << n;
            EXPECT_LE(d.max, max_bound) << n;
            ++swept;
        }
        EXPECT_GE(swept, 7u) << "the sweep covers 32 to the battery's longest";
    }

    /// Full-scale inputs, the worst the growth bound admits, through a fixed format's forward.
    template <typename S>
    void expect_full_scale_holds(double max_bound) {
        using raw          = catenae::storage_t<S>;
        constexpr int bits = 8 * static_cast<int>(sizeof(raw)) - 1;
        for (std::size_t n = 32; n <= max_n && catenae::fft_accepts<S>(n); n *= 2u) {
            std::uint32_t s     = 3u;
            double        worst = 0.0;
            for (int pattern = 0; pattern < 5; ++pattern) {
                std::vector<raw> x(n);
                for (std::size_t i = 0; i < n; ++i) {
                    const bool high = pattern == 0   ? true
                                      : pattern == 1 ? false
                                      : pattern == 2 ? (i % 2u) == 0u
                                      : pattern == 3 ? (next(s) & 1u) != 0u
                                                     : ((i * 4u / n) % 2u) == 0u;
                    x[i]            = high ? std::numeric_limits<raw>::max() : std::numeric_limits<raw>::min();
                }
                auto a = frame_of(x);
                forward<S>(plan_of<S>(n), a);
                const distance d = lsb_distance(a, golden_forward(fractions(x)), bits,
                                                catenae::fft_forward_exponent<S>(n), n / 2u + 1u);
                EXPECT_LE(d.max, max_bound) << n << " pattern " << pattern;
                worst = std::max(worst, d.max);
            }
            std::printf("[ parity ] %s N=%u full scale, %.1f LSB at most\n", bits == 15 ? "q15" : "q31",
                        static_cast<unsigned>(n), worst);
        }
    }

    /// A frame or scratch of another size fails its check before anything is written.
    template <typename S>
    void expect_boundary_checks() {
        using cx               = catenae::complex<catenae::storage_t<S>>;
        using sx               = scratch_t<S>;
        const auto        plan = plan_of<S>(256);
        const std::size_t size = catenae::fft_scratch_size<S>(256);
        std::vector<cx>   frame(130, cx{1, 2});
        std::vector<sx>   scratch(size + 1u, sx{3, 4});
        const auto        frame_before   = frame;
        const auto        scratch_before = scratch;
        CATENAE_EXPECT_CHECK(catenae::check::fft_frame_size, plan.forward(catenae::span<cx>(frame.data(), 128),
                                                                          catenae::span<sx>(scratch.data(), size)));
        CATENAE_EXPECT_CHECK(
            catenae::check::fft_scratch_size,
            plan.forward(catenae::span<cx>(frame.data(), 129), catenae::span<sx>(scratch.data(), size - 1u)));
        CATENAE_EXPECT_CHECK(
            catenae::check::fft_scratch_size,
            plan.forward(catenae::span<cx>(frame.data(), 129), catenae::span<sx>(scratch.data(), size + 1u)));
        EXPECT_EQ(std::memcmp(frame.data(), frame_before.data(), frame.size() * sizeof(cx)), 0);
        EXPECT_EQ(std::memcmp(scratch.data(), scratch_before.data(), scratch.size() * sizeof(sx)), 0);
        CATENAE_EXPECT_NO_CHECK(
            plan.forward(catenae::span<cx>(frame.data(), 129), catenae::span<sx>(scratch.data(), size)));
    }

    /// from_spec() takes 32 to 8192 and no other length, with no workspace; the scratch is N entries.
    template <typename S>
    void expect_cmsis_range() {
        static_assert(catenae::fft_accepts<S>(32) && catenae::fft_accepts<S>(8192), "");
        static_assert(!catenae::fft_accepts<S>(16) && !catenae::fft_accepts<S>(16384), "");
        static_assert(catenae::fft_scratch_size<S>(512) == 512u && catenae::fft_workspace_size<S>(512) == 0u, "");
        static_assert(std::is_same<scratch_t<S>, catenae::complex<catenae::storage_t<S>>>::value, "");
        for (const std::size_t n :
             {std::size_t{0}, std::size_t{4}, std::size_t{16}, std::size_t{48}, std::size_t{16384}}) {
            const auto made =
                catenae::fft_plan<S>::from_spec(catenae::fft_spec{n}, catenae::span<catenae::storage_t<S>>());
            ASSERT_FALSE(made.has_value()) << n;
            EXPECT_EQ(made.error(), catenae::status::out_of_range) << n;
        }
        for (const std::size_t n : {std::size_t{32}, std::size_t{8192}}) {
            const auto made =
                catenae::fft_plan<S>::from_spec(catenae::fft_spec{n}, catenae::span<catenae::storage_t<S>>());
            ASSERT_TRUE(made.has_value()) << n;
            EXPECT_EQ(made->size(), n);
        }
    }

    /// The transform is a function of its input, whatever its scratch held and wherever it lies.
    template <typename S>
    void expect_scratch_is_scratch() {
        using raw                  = catenae::storage_t<S>;
        using cx                   = catenae::complex<raw>;
        using sx                   = scratch_t<S>;
        constexpr std::size_t n    = 512;
        const auto            plan = plan_of<S>(n);
        const std::size_t     size = catenae::fft_scratch_size<S>(n);
        const auto            x    = raw_noise<raw>(n, 41u);
        std::vector<sx>       room(size + 8u);
        std::vector<cx>       first;
        for (std::size_t at = 0; at < 8u; ++at) {
            for (std::size_t i = 0; i < room.size(); ++i) {
                room[i] = {static_cast<raw>(std::numeric_limits<raw>::max() - static_cast<raw>(at)),
                           static_cast<raw>(std::numeric_limits<raw>::min() + static_cast<raw>(i % 64u))};
            }
            auto a = frame_of(x);
            plan.forward(catenae::span<cx>(a.data(), a.size()), catenae::span<sx>(room.data() + at, size));
            if (at == 0u) {
                first = a;
                continue;
            }
            ASSERT_EQ(std::memcmp(a.data(), first.data(), a.size() * sizeof(cx)), 0) << at;
        }
    }
#endif

#if CATENAE_TEST_BACKEND_Q15
    // On CMSIS-DSP's q15: the forward is the exp(-i) spectrum
    // times 2^-log2 N, every bin stored, within its floor of the double engine.
    // @relation(CAT-FFT-001, CAT-FFT-007, scope=function)
    TEST(fft_backend_q15, ForwardIsTheScaledDftWithinItsFloor) {
        // From 32 to 4096 the M55's Helium build, its input halved and its output doubled,
        // measures 1.82 to 2.54 LSB rms and 13.4 at most; the M33's scalar build 0.73 to 1.26 and
        // 10.4. Each bound is twice the worse.
        expect_fixed_forward<catenae::q15>(5.1, 27.0);
    }

    // On CMSIS-DSP's q15: full-scale inputs do not saturate.
    // @relation(CAT-FFT-007, scope=function)
    TEST(fft_backend_q15, FullScaleForwardDoesNotSaturate) {
        // At most 10.7 LSB on the M55 and 15.4 on the M33: bounded at twice the worse.
        expect_full_scale_holds<catenae::q15>(31.0);
    }

    // The lengths, the frame and the scratch on CMSIS-DSP's q15.
    // @relation(CAT-FFT-004, CAT-FFT-009, CAT-FFT-010, scope=function)
    TEST(fft_backend_q15, MakeChecksAndScratchAreTheBackEnds) {
        expect_cmsis_range<catenae::q15>();
        expect_boundary_checks<catenae::q15>();
        expect_scratch_is_scratch<catenae::q15>();
    }
#endif

#if CATENAE_TEST_BACKEND_Q31
    // On CMSIS-DSP's q31: the forward is the exp(-i) spectrum
    // times 2^-(log2 N + 1), the own engine's format, within its floor of the double engine.
    // @relation(CAT-FFT-001, CAT-FFT-007, scope=function)
    TEST(fft_backend_q31, ForwardIsTheScaledDftWithinItsFloor) {
        // Its input halved: the M55 measures 0.79 to 1.21 LSB rms and 6.0 at most, the M33 1.02 to
        // 3.77 and 26.0, from 32 to 4096. Each bound is twice the worse.
        expect_fixed_forward<catenae::q31>(7.6, 52.0);
    }

    // On CMSIS-DSP's q31: full-scale inputs do not saturate.
    // @relation(CAT-FFT-007, scope=function)
    TEST(fft_backend_q31, FullScaleForwardDoesNotSaturate) {
        // At most 4.9 LSB on the M55 and 31.7 on the M33: bounded at twice the worse.
        expect_full_scale_holds<catenae::q31>(64.0);
    }

    // On CMSIS-DSP's q31: its inverse is fixed scaling, its exponent a
    // constant of the length whatever the spectrum (log2 N, and log2 N + 1 where the library is
    // built for Helium, whose spectrum is halved first), and the frame times 2^e is the exp(+i)
    // sum (PLAN.md 5.2: no block floating on this back end).
    // @relation(CAT-FFT-002, scope=function)
    TEST(fft_backend_q31, InverseIsFixedScaling) {
        // The battery builds CMSIS-DSP with Helium wherever the core has it (cmake/, ci.yml).
#if defined(__ARM_FEATURE_MVE) && (__ARM_FEATURE_MVE & 1)
        constexpr int halved = 1;
#else
        constexpr int halved = 0;
#endif
        for (std::size_t n = 32; n <= max_n && catenae::fft_accepts<catenae::q31>(n); n *= 2u) {
            const int  fixed = catenae::detail::fft_log2(n) + halved;
            const auto plan  = plan_of<catenae::q31>(n);
            auto       bins  = frame_of(raw_noise<std::int32_t>(n, 17u));
            forward<catenae::q31>(plan, bins);
            std::vector<cx32> loud(n / 2u + 1u);
            std::vector<cx32> quiet(n / 2u + 1u);
            std::uint32_t     s = 5u;
            for (std::size_t k = 0; k <= n / 2u; ++k) {
                const auto re = static_cast<std::int32_t>(next(s) - 2147483648u);
                const auto im = static_cast<std::int32_t>(next(s) - 2147483648u);
                loud[k]       = {re, k == 0u || k == n / 2u ? 0 : im};
                quiet[k]      = {loud[k].re / 1048576, loud[k].im / 1048576};
            }
            double loud_snr = 0.0;
            for (const std::vector<cx32>* source : {&bins, &loud, &quiet}) {
                auto      frame = *source;
                const int e     = inverse<catenae::q31>(plan, frame);
                EXPECT_EQ(e, fixed) << n;
                std::vector<cxd> golden_in(source->size());
                for (std::size_t k = 0; k < source->size(); ++k) {
                    golden_in[k] = {fraction((*source)[k].re), fraction((*source)[k].im)};
                }
                const std::vector<cxd> golden = golden_sum(golden_in);
                double                 signal = 0.0;
                double                 error  = 0.0;
                for (std::size_t k = 0; k < n / 2u; ++k) {
                    const double dr = std::ldexp(fraction(frame[k].re), e) - golden[k].re;
                    const double di = std::ldexp(fraction(frame[k].im), e) - golden[k].im;
                    signal += golden[k].re * golden[k].re + golden[k].im * golden[k].im;
                    error += dr * dr + di * di;
                }
                const double snr = 10.0 * std::log10(signal / error);
                std::printf("[ parity ] q31 N=%u inverse of %s e=%d SNR %.1f dB\n", static_cast<unsigned>(n),
                            source == &bins ? "a forward's bins" : (source == &loud ? "full-scale bins" : "quiet bins"),
                            e, snr);
                if (source == &bins) {
                    // A forward's bins: the M55 measures 86.7 dB at 4096 and the M33 87.3, the
                    // least of every length; the bound is the worse less 6 dB.
                    EXPECT_GT(snr, 80.5) << n;
                }
                else if (source == &loud) {
                    // Full-scale bins hold: at least 131.9 dB on the M55 and 132.5 on the M33.
                    EXPECT_GT(snr, 125.5) << n;
                    loud_snr = snr;
                }
                else {
                    // Fixed scaling keeps no precision for a quiet spectrum: 2^-20 down, its SNR
                    // is the full-scale one's less 118.6 to 120.9 dB on both cores (20 bits are
                    // 120.4); the bound is the worse less 5.5 dB.
                    EXPECT_GT(snr, loud_snr - 126.4) << n;
                }
            }
            std::vector<cx32> zero(n / 2u + 1u, cx32{0, 0});
            EXPECT_EQ(inverse<catenae::q31>(plan, zero), fixed) << n;
            for (std::size_t k = 0; k < n / 2u; ++k) {
                EXPECT_EQ(zero[k].re, 0);
                EXPECT_EQ(zero[k].im, 0);
            }
        }
    }

    // On CMSIS-DSP's q31: a forward then an inverse returns x 2^-(e + 1); its
    // floor per length is this back end's, fixed scaling both ways (PLAN.md 5.2). From 32 to 4096
    // the M55 measures -140.7, -126.9, -127.3, -115.5, -115.6, -103.2, -103.2 and -91.4 dBFS, the
    // M33 -133.7, -121.7, -124.9, -112.8, -115.2, -103.1, -104.0 and -92.0: about 6 dB a doubling,
    // in steps of two. Each bound is the worse less 6 dB.
    // @relation(CAT-FFT-002, scope=function)
    TEST(fft_backend_q31, RoundTripFloorPerLength) {
        constexpr std::array<double, 8> bound = {-127.5, -115.5, -118.5, -106.5, -109.0, -97.0, -97.0, -85.0};
        for (std::size_t n = 32; n <= max_n && n <= 4096u; n *= 2u) {
            const auto plan = plan_of<catenae::q31>(n);
            const auto x    = raw_noise<std::int32_t>(n, 23u);
            auto       a    = frame_of(x);
            forward<catenae::q31>(plan, a);
            const int e   = inverse<catenae::q31>(plan, a);
            double    sum = 0.0;
            for (std::size_t i = 0; i < n / 2u; ++i) {
                const double dr = std::ldexp(fraction(a[i].re), e + 1) - fraction(x[2u * i]);
                const double di = std::ldexp(fraction(a[i].im), e + 1) - fraction(x[2u * i + 1u]);
                sum += dr * dr + di * di;
            }
            const double dbfs = 10.0 * std::log10(sum / static_cast<double>(n));
            std::printf("[ parity ] q31 N=%u round trip e=%d %.1f dBFS\n", static_cast<unsigned>(n), e, dbfs);
            EXPECT_LT(dbfs, bound[static_cast<std::size_t>(catenae::detail::fft_log2(n) - 5)]) << n;
        }
    }

    // The lengths, the frame and the scratch on CMSIS-DSP's q31.
    // @relation(CAT-FFT-004, CAT-FFT-009, CAT-FFT-010, scope=function)
    TEST(fft_backend_q31, MakeChecksAndScratchAreTheBackEnds) {
        expect_cmsis_range<catenae::q31>();
        expect_boundary_checks<catenae::q31>();
        expect_scratch_is_scratch<catenae::q31>();
        // And the inverse's checks.
        const auto        plan = plan_of<catenae::q31>(256);
        std::vector<cx32> frame(130);
        std::vector<cx32> scratch(256);
        CATENAE_EXPECT_CHECK(catenae::check::fft_frame_size,
                             static_cast<void>(plan.inverse(catenae::span<cx32>(frame.data(), 128),
                                                            catenae::span<cx32>(scratch.data(), 256))));
        CATENAE_EXPECT_CHECK(catenae::check::fft_scratch_size,
                             static_cast<void>(plan.inverse(catenae::span<cx32>(frame.data(), 129),
                                                            catenae::span<cx32>(scratch.data(), 255))));
    }
#endif

} // namespace
