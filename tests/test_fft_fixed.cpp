/// @file test_fft_fixed.cpp
/// @brief The real FFT's contract in q15 and q31 (include/catenae/fft.h, src/fft_fixed.h).
//
// Copyright 2026 Timothy Place
//
// The golden model is the double engine on the same input read as fractions of full scale
// (its own floor, about 1e-16, is far below every fixed-point one). Each measured floor is
// printed as a "[ floor ]" line and pinned at about twice its value on x86-64.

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
#include "fft_fingerprints.h"

#ifndef CATENAE_TEST_MAX_FFT_N
#define CATENAE_TEST_MAX_FFT_N 1048576
#endif

namespace {

    // Every test here transforms q31 on the own engine, and all but two q15 too
    // (catenae_test/fft_engines.h).
#if CATENAE_TEST_OWN_FFT_Q31
    namespace pins = catenae_test::fft_fingerprints;

    constexpr std::size_t max_n = CATENAE_TEST_MAX_FFT_N;
    // The O(N log N) sweeps stop at 65536 everywhere and at the battery's longest on the
    // bare-metal legs; above 65536 a plan is made at run time.
    constexpr std::size_t max_sweep = max_n < 65536u ? max_n : 65536u;
    // The longest constant tables the battery names: to 65536 hosted and on Hexagon, and to 256 on
    // the bare-metal legs (whose CATENAE_TEST_MAX_FFT_N is 4096), whose longer plans are made at run
    // time into RAM, the same bits (CAT-FFT-005): q15's and q31's tables to 4096 are 81,880 bytes,
    // which the M55's 2 MB code region has no room for beside the rest of the battery.
    constexpr std::size_t max_constant = max_n < 8192u ? 256u : 65536u;

    using cx16 = catenae::complex<std::int16_t>;
    using cx32 = catenae::complex<std::int32_t>;
    using cxd  = catenae::complex<double>;

    /// xorshift32.
    std::uint32_t next(std::uint32_t& s) noexcept {
        s ^= s << 13u;
        s ^= s >> 17u;
        s ^= s << 5u;
        return s;
    }

    /// Full-scale white noise in the format's raw integers.
    template <typename I>
    std::vector<I> noise(std::size_t n, std::uint32_t seed) {
        std::vector<I> x(n);
        std::uint32_t  s = seed;
        for (I& v : x) {
            const std::uint32_t r = next(s);
            v = static_cast<I>(static_cast<std::int32_t>(sizeof(I) == 2u ? (r >> 16u) - 32768u : r - 2147483648u));
        }
        return x;
    }

    /// The fraction of full scale a raw value is: x 2^-15 or x 2^-31.
    template <typename I>
    double fraction(I v) {
        return static_cast<double>(v) / (sizeof(I) == 2u ? 32768.0 : 2147483648.0);
    }

    template <typename I>
    std::vector<catenae::complex<I>> frame_of(const std::vector<I>& x) {
        std::vector<catenae::complex<I>> a(x.size() / 2u + 1u);
        for (std::size_t i = 0; i < x.size() / 2u; ++i) {
            a[i] = {x[2u * i], x[2u * i + 1u]};
        }
        return a;
    }

    /// A plan of any length and the storage it may view: the constant tables to 65536 within
    /// the battery's longest, a plan made at run time beyond.
    template <typename S>
    struct held_plan {
        std::vector<catenae::storage_t<S>> storage;
        catenae::fft_plan<S>               plan;
    };

    template <typename S, std::size_t L>
    bool fixed_plan_of(std::size_t n, catenae::fft_plan<S>& plan) {
        if constexpr (L <= max_n && L <= max_constant && L <= catenae::fft_max_table_size) {
            if (n == L) {
                plan = catenae::fft_plan<S>(catenae::fft_plan<S>::template of<L>());
                return true;
            }
            return fixed_plan_of<S, 2u * L>(n, plan);
        }
        else {
            static_cast<void>(n);
            static_cast<void>(plan);
            return false;
        }
    }

    template <typename S>
    held_plan<S> plan_of(std::size_t n) {
        held_plan<S> held{{}, catenae::fft_plan<S>(catenae::fft_plan<S>::template of<4>())};
        if (fixed_plan_of<S, 4u>(n, held.plan)) {
            return held;
        }
        held.storage.resize(catenae::fft_workspace_size<S>(n));
        const auto made = catenae::fft_plan<S>::from_spec(
            catenae::fft_spec{n}, catenae::span<catenae::storage_t<S>>(held.storage.data(), held.storage.size()));
        if (!made.has_value()) {
            ADD_FAILURE() << "no plan of length " << n;
            return held;
        }
        held.plan = *made;
        return held;
    }

    /// The double engine's forward of x read as fractions: the golden spectrum.
    template <typename I>
    std::vector<cxd> golden_forward(const std::vector<I>& x) {
        std::vector<double> d(x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            d[i] = fraction(x[i]);
        }
        auto       a    = frame_of(d);
        const auto held = plan_of<double>(x.size());
        // Through the scratch the double engine takes: none on the own engine, vDSP's on its leg.
        std::vector<catenae::fft_plan<double>::scratch_type> scratch(catenae::fft_scratch_size<double>(x.size()));
        held.plan.forward(catenae::span<cxd>(a.data(), a.size()),
                          catenae::span<catenae::fft_plan<double>::scratch_type>(scratch.data(), scratch.size()));
        return a;
    }

    /// The full exp(+i) sum of a spectrum read as fractions, from the double engine: N/2 entries.
    template <typename I>
    std::vector<cxd> golden_sum(const std::vector<catenae::complex<I>>& bins) {
        std::vector<cxd> a(bins.size());
        for (std::size_t k = 0; k < bins.size(); ++k) {
            a[k] = {fraction(bins[k].re), fraction(bins[k].im)};
        }
        const std::size_t                                    n    = 2u * (bins.size() - 1u);
        const auto                                           held = plan_of<double>(n);
        std::vector<catenae::fft_plan<double>::scratch_type> scratch(catenae::fft_scratch_size<double>(n));
        const int                                            e =
            held.plan.inverse(catenae::span<cxd>(a.data(), a.size()),
                              catenae::span<catenae::fft_plan<double>::scratch_type>(scratch.data(), scratch.size()));
        for (cxd& v : a) {
            v = {std::ldexp(v.re, e), std::ldexp(v.im, e)};
        }
        a.resize(n / 2u);
        return a;
    }

    /// The distance of an output from its golden values, in the output's own LSB.
    struct distance {
        double rms;
        double max;
    };

    /// out (raw, in LSB of 2^-frac each) against golden (fractions), golden scaled by 2^-shift.
    template <typename I>
    distance lsb_distance(const std::vector<catenae::complex<I>>& out, const std::vector<cxd>& golden, int frac,
                          int shift, std::size_t count) {
        double sum = 0.0;
        double big = 0.0;
        for (std::size_t k = 0; k < count; ++k) {
            const double gr = std::ldexp(golden[k].re, frac - shift);
            const double gi = std::ldexp(golden[k].im, frac - shift);
            const double dr = static_cast<double>(out[k].re) - gr;
            const double di = static_cast<double>(out[k].im) - gi;
            sum += dr * dr + di * di;
            big = std::max(big, std::max(std::fabs(dr), std::fabs(di)));
        }
        return {std::sqrt(sum / static_cast<double>(2u * count)), big};
    }

#if CATENAE_TEST_OWN_FFT_Q15
    /// The q15 forward in place, through scratch of its own.
    void forward_q15(const catenae::fft_plan<catenae::q15>& plan, std::vector<cx16>& frame) {
        std::vector<cx32> scratch(catenae::fft_scratch_size<catenae::q15>(plan.size()));
        plan.forward(catenae::span<cx16>(frame.data(), frame.size()),
                     catenae::span<cx32>(scratch.data(), scratch.size()));
    }

    // The fixed forward is the exp(-i) spectrum times
    // 2^-(log2 N) in Q0.15 and 2^-(log2 N + 1) in Q0.31, every bin stored, at a floor that does
    // not depend on the length or the level (Welch, 1969).
    // @relation(CAT-FFT-001, CAT-FFT-007, scope=function)
    TEST(fft_fixed, ForwardIsTheScaledExpMinusDft) {
        for (std::size_t n = 4; n <= max_sweep; n *= 2u) {
            const auto x15 = noise<std::int16_t>(n, 11u);
            const auto x31 = noise<std::int32_t>(n, 11u);
            auto       a15 = frame_of(x15);
            auto       a31 = frame_of(x31);
            forward_q15(plan_of<catenae::q15>(n).plan, a15);
            plan_of<catenae::q31>(n).plan.forward(catenae::span<cx32>(a31.data(), a31.size()));
            EXPECT_EQ(a15[0].im, 0);
            EXPECT_EQ(a15[n / 2u].im, 0);
            EXPECT_EQ(a31[0].im, 0);
            EXPECT_EQ(a31[n / 2u].im, 0);
            const distance d15 =
                lsb_distance(a15, golden_forward(x15), 15, catenae::fft_forward_exponent<catenae::q15>(n), n / 2u + 1u);
            const distance d31 =
                lsb_distance(a31, golden_forward(x31), 31, catenae::fft_forward_exponent<catenae::q31>(n), n / 2u + 1u);
            std::printf("[ floor ] forward N=%u q15 %.3f LSB rms %.3f max; q31 %.3f LSB rms %.3f max\n",
                        static_cast<unsigned>(n), d15.rms, d15.max, d31.rms, d31.max);
            // DspTap's measured 0.26 to 0.30 LSB (Q15, the narrow's own rounding) and 0.67 to
            // 0.75 (Q31, with the round-half-up bias): the same bits, conjugated.
            EXPECT_LT(d15.rms, 0.32) << n;
            EXPECT_LT(d31.rms, 0.85) << n;
            EXPECT_LE(d15.max, 1.0) << n;
            EXPECT_LT(d31.max, 8.5) << n;
        }
    }

    // Full-scale inputs, the worst the growth bound admits, do not saturate.
    // @relation(CAT-FFT-007, scope=function)
    TEST(fft_fixed, FullScaleForwardDoesNotSaturate) {
        for (std::size_t n = 4; n <= max_sweep; n *= 2u) {
            std::uint32_t s = 3u;
            for (int pattern = 0; pattern < 5; ++pattern) {
                std::vector<std::int16_t> x15(n);
                std::vector<std::int32_t> x31(n);
                for (std::size_t i = 0; i < n; ++i) {
                    bool high = false;
                    switch (pattern) {
                    case 0:
                        high = true;
                        break; // the largest constant
                    case 1:
                        high = false;
                        break; // the most negative one
                    case 2:
                        high = (i % 2u) == 0u;
                        break; // Nyquist at full scale
                    case 3:
                        high = (next(s) & 1u) != 0u;
                        break; // binary noise
                    default:
                        high = ((i * 4u / n) % 2u) == 0u;
                        break; // a square wave at bin 2
                    }
                    x15[i] = high ? std::numeric_limits<std::int16_t>::max() : std::numeric_limits<std::int16_t>::min();
                    x31[i] = high ? std::numeric_limits<std::int32_t>::max() : std::numeric_limits<std::int32_t>::min();
                }
                auto a15 = frame_of(x15);
                auto a31 = frame_of(x31);
                forward_q15(plan_of<catenae::q15>(n).plan, a15);
                plan_of<catenae::q31>(n).plan.forward(catenae::span<cx32>(a31.data(), a31.size()));
                const distance d15 = lsb_distance(a15, golden_forward(x15), 15,
                                                  catenae::fft_forward_exponent<catenae::q15>(n), n / 2u + 1u);
                const distance d31 = lsb_distance(a31, golden_forward(x31), 31,
                                                  catenae::fft_forward_exponent<catenae::q31>(n), n / 2u + 1u);
                // A saturated value would be off by a large part of full scale.
                EXPECT_LE(d15.max, 1.0) << n << " pattern " << pattern;
                EXPECT_LT(d31.max, 8.5) << n << " pattern " << pattern;
            }
        }
    }

#endif

    // The q31 inverse is block floating, its exponent the larger the louder
    // the spectrum, from 1 to log2 N + 2, and the frame x 2^e is the exp(+i) sum.
    // @relation(CAT-FFT-002, scope=function)
    TEST(fft_fixed, Q31InverseIsBlockFloating) {
        for (std::size_t n = 4; n <= max_sweep; n *= 2u) {
            const auto  held = plan_of<catenae::q31>(n); // its storage outlives the plan
            const auto& plan = held.plan;
            const int   top  = catenae::detail::fft_log2(n) + 2;
            auto        bins = frame_of(noise<std::int32_t>(n, 17u));
            plan.forward(catenae::span<cx32>(bins.data(), bins.size()));
            // A full-scale spectrum, the forward's output, and the same 2^-20 quieter.
            std::vector<cx32> loud(n / 2u + 1u);
            std::vector<cx32> quiet(n / 2u + 1u);
            std::uint32_t     s = 5u;
            for (std::size_t k = 0; k <= n / 2u; ++k) {
                const auto re = static_cast<std::int32_t>(next(s) - 2147483648u);
                const auto im = static_cast<std::int32_t>(next(s) - 2147483648u);
                loud[k]       = {re, k == 0u || k == n / 2u ? 0 : im};
                quiet[k]      = {loud[k].re / 1048576, loud[k].im / 1048576};
            }
            for (const std::vector<cx32>* source : {&bins, &loud, &quiet}) {
                auto      frame = *source;
                const int e     = plan.inverse(catenae::span<cx32>(frame.data(), frame.size()));
                EXPECT_GE(e, 1) << n;
                EXPECT_LE(e, top) << n;
                const std::vector<cxd> golden = golden_sum(*source);
                double                 signal = 0.0;
                double                 error  = 0.0;
                for (std::size_t k = 0; k < n / 2u; ++k) {
                    const double dr = std::ldexp(fraction(frame[k].re), e) - golden[k].re;
                    const double di = std::ldexp(fraction(frame[k].im), e) - golden[k].im;
                    signal += golden[k].re * golden[k].re + golden[k].im * golden[k].im;
                    error += dr * dr + di * di;
                }
                if (source != &quiet) {
                    // Loud spectra: an SNR that falls about 3 dB a doubling of N, pinned 7 to 12 dB
                    // below what x86-64 measures at every length.
                    const double snr = 10.0 * std::log10(signal / error);
                    std::printf("[ floor ] inverse N=%u %s e=%d SNR %.1f dB\n", static_cast<unsigned>(n),
                                source == &bins ? "a forward's bins" : "full-scale bins", e, snr);
                    EXPECT_GT(snr, 169.0 - 3.0 * (top - 2)) << n;
                }
                else {
                    // A quiet spectrum is held at the least exponent, 1, and its error is the
                    // rounding of stages that shift nothing, in its own LSB (2^-30).
                    const distance d = lsb_distance(frame, golden, 31, e, n / 2u);
                    std::printf("[ floor ] inverse N=%u quiet bins e=%d %.3f LSB rms\n", static_cast<unsigned>(n), e,
                                d.rms);
                    EXPECT_EQ(e, 1) << n;
                    EXPECT_LT(d.rms, 0.5 + 0.5 * std::sqrt(static_cast<double>(n))) << n;
                }
            }
            // The quiet spectrum keeps its precision: its exponent is 20 below the loud one's or 1.
            auto      lf = loud;
            auto      qf = quiet;
            const int el = plan.inverse(catenae::span<cx32>(lf.data(), lf.size()));
            const int eq = plan.inverse(catenae::span<cx32>(qf.data(), qf.size()));
            EXPECT_LT(eq, el) << n;
            // Silence returns e = 1 and silence.
            std::vector<cx32> zero(n / 2u + 1u, cx32{0, 0});
            EXPECT_EQ(plan.inverse(catenae::span<cx32>(zero.data(), zero.size())), 1) << n;
            for (std::size_t k = 0; k < n / 2u; ++k) {
                EXPECT_EQ(zero[k].re, 0);
                EXPECT_EQ(zero[k].im, 0);
            }
        }
    }

    // q31's forward then inverse returns x 2^-(e + 1); its floor, in dBFS
    // per length, is what D38 states for resynthesis (PLAN.md 5.2 quotes what this prints at 256,
    // 512, 1024 and 4096: -154.2, -152.0, -148.8 and -142.8 dBFS on x86-64).
    // @relation(CAT-FFT-002, scope=function)
    TEST(fft_fixed, Q31RoundTripFloorPerLength) {
        for (std::size_t n = 4; n <= max_sweep; n *= 2u) {
            const auto  held = plan_of<catenae::q31>(n); // its storage outlives the plan
            const auto& plan = held.plan;
            const auto  x    = noise<std::int32_t>(n, 23u);
            auto        a    = frame_of(x);
            plan.forward(catenae::span<cx32>(a.data(), a.size()));
            const int e   = plan.inverse(catenae::span<cx32>(a.data(), a.size()));
            double    sum = 0.0;
            for (std::size_t i = 0; i < n / 2u; ++i) {
                const double dr = std::ldexp(fraction(a[i].re), e + 1) - fraction(x[2u * i]);
                const double di = std::ldexp(fraction(a[i].im), e + 1) - fraction(x[2u * i + 1u]);
                sum += dr * dr + di * di;
            }
            const double dbfs = 10.0 * std::log10(sum / static_cast<double>(n));
            std::printf("[ floor ] round trip N=%u q31 e=%d %.1f dBFS\n", static_cast<unsigned>(n), e, dbfs);
            EXPECT_LT(dbfs, -120.0) << n;
        }
    }

#if CATENAE_TEST_OWN_FFT_Q15
    /// FNV-1a-64 over each value's bits, one word per step.
    template <typename I>
    std::uint64_t fold(std::uint64_t h, const std::vector<catenae::complex<I>>& v, std::size_t count) {
        using bits = std::make_unsigned_t<I>;
        for (std::size_t i = 0; i < count; ++i) {
            for (const I s : {v[i].re, v[i].im}) {
                h ^= static_cast<bits>(s);
                h *= 0x100000001b3u;
            }
        }
        return h;
    }

    /// q15: the forward's N/2 + 1 bins of the fixed input. q31: those, then the inverse's N/2.
    template <typename S>
    std::uint64_t fingerprint(std::size_t n) {
        using raw       = catenae::storage_t<S>;
        auto       a    = frame_of(noise<raw>(n, pins::seed));
        const auto held = plan_of<S>(n);
        if constexpr (std::is_same<S, catenae::q15>::value) {
            forward_q15(held.plan, a);
            return fold(0xcbf29ce484222325u, a, a.size());
        }
        else {
            held.plan.forward(catenae::span<cx32>(a.data(), a.size()));
            const std::uint64_t h = fold(0xcbf29ce484222325u, a, a.size());
            const int           e = held.plan.inverse(catenae::span<cx32>(a.data(), a.size()));
            return fold(h ^ static_cast<std::uint64_t>(e), a, n / 2u);
        }
    }

    // @relation(CAT-FFT-003, scope=function)
    TEST(fft_fixed, OutputBitsAreThePins) {
        std::size_t i = 0;
        for (std::size_t n = 4; n <= max_n; n *= 2u, ++i) {
            const std::uint64_t q15 = fingerprint<catenae::q15>(n);
            const std::uint64_t q31 = fingerprint<catenae::q31>(n);
            std::printf("[ fingerprint ] q15 N=%u 0x%08x%08x q31 0x%08x%08x\n", static_cast<unsigned>(n),
                        static_cast<unsigned>(q15 >> 32u), static_cast<unsigned>(q15 & 0xffffffffu),
                        static_cast<unsigned>(q31 >> 32u), static_cast<unsigned>(q31 & 0xffffffffu));
            EXPECT_EQ(q15, pins::q15_pins[i]) << n;
            EXPECT_EQ(q31, pins::q31_pins[i]) << n;
        }
        EXPECT_GE(i, 11u) << "the sweep reaches N = 4096 on every leg";
    }

    // A plan made at run time holds the constant tables and transforms to
    // the same bits, in both formats.
    // @relation(CAT-FFT-005, scope=function)
    TEST(fft_fixed, APlanMadeAtRunTimeHoldsTheConstantTables) {
        for (std::size_t n = 4; n <= max_sweep; n *= 2u) {
            std::vector<std::int16_t> t15(catenae::fft_workspace_size<catenae::q15>(n));
            std::vector<std::int32_t> t31(catenae::fft_workspace_size<catenae::q31>(n));
            const auto                m15 = catenae::fft_plan<catenae::q15>::from_spec(
                catenae::fft_spec{n}, catenae::span<std::int16_t>(t15.data(), t15.size()));
            const auto m31 = catenae::fft_plan<catenae::q31>::from_spec(
                catenae::fft_spec{n}, catenae::span<std::int32_t>(t31.data(), t31.size()));
            ASSERT_TRUE(m15.has_value() && m31.has_value()) << n;
            auto a = frame_of(noise<std::int16_t>(n, 5u));
            auto b = a;
            forward_q15(*m15, a);
            forward_q15(plan_of<catenae::q15>(n).plan, b);
            EXPECT_EQ(std::memcmp(a.data(), b.data(), a.size() * sizeof a[0]), 0) << n;
            auto c = frame_of(noise<std::int32_t>(n, 5u));
            auto d = c;
            m31->forward(catenae::span<cx32>(c.data(), c.size()));
            plan_of<catenae::q31>(n).plan.forward(catenae::span<cx32>(d.data(), d.size()));
            EXPECT_EQ(std::memcmp(c.data(), d.data(), c.size() * sizeof c[0]), 0) << n;
            EXPECT_EQ(m31->inverse(catenae::span<cx32>(c.data(), c.size())),
                      plan_of<catenae::q31>(n).plan.inverse(catenae::span<cx32>(d.data(), d.size())));
            EXPECT_EQ(std::memcmp(c.data(), d.data(), c.size() * sizeof c[0]), 0) << n;
        }
        // The table values themselves: q15 holds q31's values as halves, low first.
        constexpr std::size_t checked = max_constant < 1024u ? 256u : 1024u;
        constexpr std::size_t post    = 2u * (3u * (checked / 2u) / 4u); // the post-pass's first value
        const auto&           c15     = catenae::fft_tables<catenae::q15, checked>::values;
        const auto&           c31     = catenae::fft_tables<catenae::q31, checked>::values;
        ASSERT_EQ(c15.size(), 2u * c31.size());
        static_assert(catenae::fft_table_size<catenae::q31>(1024) == 2u * (3u * 512u / 4u + 256u), "");
        for (std::size_t i = 0; i < c31.size(); ++i) {
            const std::int32_t v = static_cast<std::int32_t>(c15[2u * i + 1u]) * 65536
                                   + static_cast<std::int32_t>(static_cast<std::uint16_t>(c15[2u * i]));
            ASSERT_EQ(v, c31[i]) << i;
        }
        // The kernel's first twiddle is 1.0 in Q1.30, and the post-pass's first is (1/2, 1/2).
        EXPECT_EQ(c31[0], 1073741824);
        EXPECT_EQ(c31[1], 0);
        EXPECT_EQ(c31[post], 536870912);
        EXPECT_EQ(c31[post + 1u], 536870912);
    }

    // Plans are constants; a q15 transform writes only its
    // frame and its scratch, so two frames through one plan, interleaved, give what each gives.
    // @relation(CAT-FFT-006, CAT-FFT-010, scope=function)
    TEST(fft_fixed, PlansAreSharedConstantsAndScratchIsTheCallers) {
        static_assert(std::is_trivially_copyable<catenae::fft_plan<catenae::q15>>::value, "");
        static_assert(std::is_trivially_copyable<catenae::fft_plan<catenae::q31>>::value, "");
        static_assert(catenae::fft_scratch_size<catenae::q15>(512) == 256u, "");
        static_assert(catenae::fft_scratch_size<catenae::q31>(512) == 0u, "");
#if CATENAE_TEST_OWN_FFT_F32
        static_assert(catenae::fft_scratch_size<float>(512) == 0u, "");
#endif
        constexpr auto    plan = catenae::fft_plan<catenae::q15>::of<256>();
        auto              a    = frame_of(noise<std::int16_t>(256, 9u));
        auto              b    = frame_of(noise<std::int16_t>(256, 10u));
        auto              c    = a;
        std::vector<cx32> sa(128);
        std::vector<cx32> sb(128);
        plan.forward(catenae::span<cx16>(a.data(), a.size()), catenae::span<cx32>(sa.data(), sa.size()));
        plan.forward(catenae::span<cx16>(b.data(), b.size()), catenae::span<cx32>(sb.data(), sb.size()));
        // The same scratch again, holding what the last transform left: it is scratch only.
        plan.forward(catenae::span<cx16>(c.data(), c.size()), catenae::span<cx32>(sb.data(), sb.size()));
        EXPECT_EQ(std::memcmp(a.data(), c.data(), a.size() * sizeof a[0]), 0);
        // The static-extent forms give the same bits.
        std::array<cx16, 129> fixed_frame{};
        std::array<cx32, 128> fixed_scratch{};
        const auto            x = noise<std::int16_t>(256, 9u);
        for (std::size_t i = 0; i < 128u; ++i) {
            fixed_frame[i] = {x[2u * i], x[2u * i + 1u]};
        }
        plan.forward(fixed_frame, fixed_scratch);
        EXPECT_EQ(std::memcmp(fixed_frame.data(), a.data(), sizeof fixed_frame), 0);
        cx16 c_frame[129]{};
        cx32 c_scratch[128]{};
        for (std::size_t i = 0; i < 128u; ++i) {
            c_frame[i] = {x[2u * i], x[2u * i + 1u]};
        }
        plan.forward(c_frame, c_scratch);
        EXPECT_EQ(std::memcmp(c_frame, a.data(), sizeof c_frame), 0);
        // q31 takes no scratch, and its fixed plan the frame of static extent.
        constexpr auto        q31 = catenae::fft_plan<catenae::q31>::of<256>();
        std::array<cx32, 129> f31{};
        const auto            x31 = noise<std::int32_t>(256, 4u);
        for (std::size_t i = 0; i < 128u; ++i) {
            f31[i] = {x31[2u * i], x31[2u * i + 1u]};
        }
        auto v31 = frame_of(x31);
        q31.forward(f31);
        catenae::fft_plan<catenae::q31>(q31).forward(catenae::span<cx32>(v31.data(), v31.size()));
        EXPECT_EQ(std::memcmp(f31.data(), v31.data(), sizeof f31), 0);
    }

    // Scratch or a frame of another size fails its boundary
    // check before anything is written.
    // @relation(CAT-FFT-010, CAT-FFT-009, scope=function)
    TEST(fft_fixed, ScratchOfAnotherSizeFailsTheBoundaryCheck) {
        const auto        plan = catenae::fft_plan<catenae::q15>(catenae::fft_plan<catenae::q15>::of<256>());
        std::vector<cx16> frame(129, cx16{1, 2});
        std::vector<cx32> scratch(129, cx32{3, 4});
        const auto        frame_before   = frame;
        const auto        scratch_before = scratch;
        CATENAE_EXPECT_CHECK(catenae::check::fft_scratch_size, plan.forward(catenae::span<cx16>(frame.data(), 129),
                                                                            catenae::span<cx32>(scratch.data(), 127)));
        CATENAE_EXPECT_CHECK(catenae::check::fft_scratch_size, plan.forward(catenae::span<cx16>(frame.data(), 129),
                                                                            catenae::span<cx32>(scratch.data(), 129)));
        CATENAE_EXPECT_CHECK(catenae::check::fft_frame_size, plan.forward(catenae::span<cx16>(frame.data(), 128),
                                                                          catenae::span<cx32>(scratch.data(), 128)));
        EXPECT_EQ(std::memcmp(frame.data(), frame_before.data(), frame.size() * sizeof frame[0]), 0);
        EXPECT_EQ(std::memcmp(scratch.data(), scratch_before.data(), scratch.size() * sizeof scratch[0]), 0);
        CATENAE_EXPECT_NO_CHECK(
            plan.forward(catenae::span<cx16>(frame.data(), 129), catenae::span<cx32>(scratch.data(), 128)));
        // q31's frame check, in both directions.
        const auto        p31 = catenae::fft_plan<catenae::q31>(catenae::fft_plan<catenae::q31>::of<256>());
        std::vector<cx32> f31(130);
        CATENAE_EXPECT_CHECK(catenae::check::fft_frame_size, p31.forward(catenae::span<cx32>(f31.data(), 130)));
        CATENAE_EXPECT_CHECK(catenae::check::fft_frame_size,
                             static_cast<void>(p31.inverse(catenae::span<cx32>(f31.data(), 128))));
    }

    // Across the fixed formats: q15's forward is q31's, on the same input
    // widened, within the narrow's rounding (half an LSB of Q0.15) and q31's own floor.
    // @relation(CAT-FFT-001, scope=function)
    TEST(fft_fixed, Q15AgreesWithQ31) {
        for (std::size_t n = 4; n <= max_sweep; n *= 2u) {
            const auto                x15 = noise<std::int16_t>(n, 31u);
            std::vector<std::int32_t> x31(n);
            for (std::size_t i = 0; i < n; ++i) {
                x31[i] = static_cast<std::int32_t>(x15[i]) * 65536;
            }
            auto a15 = frame_of(x15);
            auto a31 = frame_of(x31);
            forward_q15(plan_of<catenae::q15>(n).plan, a15);
            plan_of<catenae::q31>(n).plan.forward(catenae::span<cx32>(a31.data(), a31.size()));
            double worst = 0.0;
            for (std::size_t k = 0; k <= n / 2u; ++k) {
                // q31's bins are one bit lower (its pre-shift): x 2^-16 then x 2 is Q0.15.
                const double r = static_cast<double>(a31[k].re) / 32768.0;
                const double i = static_cast<double>(a31[k].im) / 32768.0;
                worst          = std::max(worst, std::max(std::fabs(a15[k].re - r), std::fabs(a15[k].im - i)));
            }
            EXPECT_LE(worst, 0.5 + 1.0 / 16384.0) << n;
        }
    }

    // For the fixed formats: from_spec() refuses a length and a workspace alike.
    // @relation(CAT-FFT-004, scope=function)
    TEST(fft_fixed, MakeRefusesALengthOrAShortWorkspace) {
        std::vector<std::int16_t> t15(catenae::fft_workspace_size<catenae::q15>(1024));
        std::vector<std::int32_t> t31(catenae::fft_workspace_size<catenae::q31>(1024));
        for (const std::size_t n : {0u, 2u, 3u, 12u, 2097152u}) {
            const auto a = catenae::fft_plan<catenae::q15>::from_spec(
                catenae::fft_spec{n}, catenae::span<std::int16_t>(t15.data(), t15.size()));
            const auto b = catenae::fft_plan<catenae::q31>::from_spec(
                catenae::fft_spec{n}, catenae::span<std::int32_t>(t31.data(), t31.size()));
            ASSERT_FALSE(a.has_value() || b.has_value()) << n;
            EXPECT_EQ(a.error(), catenae::status::out_of_range);
            EXPECT_EQ(b.error(), catenae::status::out_of_range);
        }
        const auto short15 = catenae::fft_plan<catenae::q15>::from_spec(
            catenae::fft_spec{1024}, catenae::span<std::int16_t>(t15.data(), t15.size() - 1u));
        const auto short31 = catenae::fft_plan<catenae::q31>::from_spec(
            catenae::fft_spec{1024}, catenae::span<std::int32_t>(t31.data(), t31.size() - 1u));
        ASSERT_FALSE(short15.has_value() || short31.has_value());
        EXPECT_EQ(short15.error(), catenae::status::size_mismatch);
        EXPECT_EQ(short31.error(), catenae::status::size_mismatch);
    }

#endif
#endif

} // namespace
