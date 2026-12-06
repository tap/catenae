/// @file test_stft.cpp
/// @brief The STFT and its inverse (include/catenae/stft.h).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "analyzer_support.h"
#include "catenae/chain.h"
#include "catenae/detail/shift.h"
#include "catenae/fft.h"
#include "catenae/steady.h"
#include "catenae/stft.h"
#include "catenae/window.h"
#include "catenae_test/fft_engines.h"
#include "catenae_test/harness.h"

// The longest FFT the battery runs: 2^20 hosted, 65536 under Hexagon's emulator, 4096 on the
// bare-metal legs (tests/CMakeLists.txt).
#ifndef CATENAE_TEST_MAX_FFT_N
#define CATENAE_TEST_MAX_FFT_N 1048576
#endif

namespace {

    template <typename T>
    class stft : public ::testing::Test {};

    using floating = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(stft, floating, );

    /// What a stage writes over `in`, in calls of 1 to `largest` frames (all at once for 0),
    /// from storage filled with garbage and reset.
    template <typename Stage>
    std::vector<typename catenae_test::driver<Stage>::out_value>
    run_chunked(const Stage& stage, const std::vector<typename catenae_test::driver<Stage>::value_type>& in,
                std::size_t largest, std::uint32_t seed) {
        using driver_t           = catenae_test::driver<Stage>;
        auto              d      = std::make_unique<driver_t>(stage, static_cast<unsigned char>(0x5A));
        const std::size_t frames = in.size() / driver_t::in_channels;
        std::vector<typename driver_t::out_value> out;
        const std::vector<std::size_t>            sizes =
            largest == 0 ? std::vector<std::size_t>{frames} : catenae_test::chunks(frames, largest, seed);
        std::size_t from = 0;
        for (const std::size_t n : sizes) {
            d->run(in, from, n, out);
            from += n;
        }
        return out;
    }

    /// The forward of each hop's segment, written out: frame k's segment is samples (k + 1) Hop - N
    /// to (k + 1) Hop - 1, 0 before the first, each times w.
    template <typename T, std::size_t N, std::size_t Hop, std::size_t Ch>
    std::vector<catenae::complex<T>> expected_frames(const std::vector<T>& x, const catenae::window_design<T, N>& w) {
        constexpr std::size_t                 bins   = N / 2 + 1;
        const std::size_t                     frames = x.size() / Ch;
        std::vector<catenae::complex<T>>      out;
        std::array<catenae::complex<T>, bins> f{};
        for (std::size_t end = Hop; end <= frames; end += Hop) {
            for (std::size_t c = 0; c < Ch; ++c) {
                const auto at = [&](std::size_t n) {
                    const auto i = static_cast<std::ptrdiff_t>(end) - static_cast<std::ptrdiff_t>(N)
                                   + static_cast<std::ptrdiff_t>(n);
                    return i < 0 ? T{0} : x[std::size_t(i) * Ch + c];
                };
                for (std::size_t n = 0; n < N / 2; ++n) {
                    f[n] = catenae::complex<T>{at(2 * n) * w[2 * n], at(2 * n + 1) * w[2 * n + 1]};
                }
                f[N / 2] = catenae::complex<T>{T{0}, T{0}};
                catenae_test::fft_forward<T, N>(f);
                out.insert(out.end(), f.begin(), f.end());
            }
        }
        return out;
    }

    // @relation(CAT-STFT-001, scope=function)
    TYPED_TEST(stft, FramesAreTheWindowsForward) {
        using sample             = TypeParam;
        constexpr std::size_t n  = 64;
        constexpr std::size_t hp = 16;
        constexpr std::size_t ch = 2;
        using stage_t            = catenae::stft<sample, n, hp, ch>;
        static_assert(stage_t::rate_ratio == (catenae::ratio{1, hp}) && stage_t::input_group == hp, "a frame a hop");
        static_assert(stage_t::max_shortfall == (catenae::ratio{hp - 1, hp})
                          && stage_t::max_lead == (catenae::ratio{0, 1}),
                      "behind by under a frame, never ahead");
        static_assert(stage_t::exact_latency == (catenae::ratio{3, 1}), "(N - Hop) / Hop of its frames");
        const stage_t stage{catenae::window::hann};
        const auto    in       = analyzer_test::noise<sample>(ch * (hp * 23 + 5), 3);
        const auto    expected = expected_frames<sample, n, hp, ch>(in, stage.window());
        for (const std::size_t largest : {std::size_t{0}, std::size_t{1}, std::size_t{7}, hp, 3 * hp}) {
            const auto got = run_chunked(stage, in, largest, 9);
            ASSERT_EQ(got.size(), expected.size()) << largest;
            EXPECT_EQ(std::memcmp(got.data(), expected.data(), got.size() * sizeof(got[0])), 0) << largest;
        }
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true));
        EXPECT_TRUE(catenae_test::chunking_is_bit_exact(stage));
    }

    /// The overlap-add of each frame's inverse times w, divided as the card says, written out.
    template <typename T, std::size_t N, std::size_t Hop, std::size_t Ch>
    std::vector<T> expected_samples(const std::vector<catenae::complex<T>>& spectra,
                                    const catenae::window_design<T, N>&     w) {
        constexpr std::size_t bins = N / 2 + 1;
        std::array<T, Hop>    scale{};
        for (std::size_t r = 0; r < Hop; ++r) {
            T squares = T{0};
            for (std::size_t n = r; n < N; n += Hop) {
                squares += w[n] * w[n];
            }
            scale[r] = (T{2} / static_cast<T>(N)) / squares;
        }
        const std::size_t                     frames = spectra.size() / (Ch * bins);
        std::vector<T>                        out(frames * Hop * Ch);
        std::vector<T>                        sum(Ch * (frames * Hop + N), T{0});
        std::array<catenae::complex<T>, bins> f{};
        for (std::size_t k = 0; k < frames; ++k) {
            for (std::size_t c = 0; c < Ch; ++c) {
                std::copy(spectra.begin() + std::ptrdiff_t((k * Ch + c) * bins),
                          spectra.begin() + std::ptrdiff_t((k * Ch + c + 1) * bins), f.begin());
                static_cast<void>(catenae_test::fft_inverse<T, N>(f));
                T* const a = sum.data() + c * (frames * Hop + N) + k * Hop;
                for (std::size_t n = 0; n < N / 2; ++n) {
                    a[2 * n] += f[n].re * w[2 * n];
                    a[2 * n + 1] += f[n].im * w[2 * n + 1];
                }
                for (std::size_t i = 0; i < Hop; ++i) {
                    out[(k * Hop + i) * Ch + c] = a[i] * scale[i];
                }
            }
        }
        return out;
    }

    // @relation(CAT-STFT-002, scope=function)
    TYPED_TEST(stft, SamplesAreTheLeastSquaresOverlapAdd) {
        using sample             = TypeParam;
        constexpr std::size_t n  = 64;
        constexpr std::size_t hp = 16;
        constexpr std::size_t ch = 2;
        using stage_t            = catenae::istft<sample, n, hp, ch>;
        static_assert(stage_t::rate_ratio == (catenae::ratio{hp, 1}) && stage_t::input_group == 1
                          && stage_t::output_quantum == hp,
                      "a hop of samples a frame");
        const stage_t stage{catenae::window::hann};
        // Spectra of any values: the least-squares signal of a modified spectrum.
        const auto                            spectra = analyzer_test::noise<sample>(2 * ch * (n / 2 + 1) * 19, 5);
        std::vector<catenae::complex<sample>> in(spectra.size() / 2);
        std::memcpy(in.data(), spectra.data(), spectra.size() * sizeof(sample));
        const auto expected = expected_samples<sample, n, hp, ch>(in, stage.window());
        for (const std::size_t largest : {std::size_t{0}, std::size_t{1}, std::size_t{4}}) {
            const auto got = run_chunked(stage, in, largest, 11);
            ASSERT_EQ(got.size(), expected.size()) << largest;
            EXPECT_EQ(std::memcmp(got.data(), expected.data(), got.size() * sizeof(got[0])), 0) << largest;
        }
        // 200 frames of spectra, 3200 samples out: the harness's default 2000 frames are 1 MB of
        // input, past the M55 image's heap beside the output they write.
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 200));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage, 200));
        EXPECT_TRUE(catenae_test::chunking_is_bit_exact(stage, 200));
    }

    /// The largest |y[m] - x[m - delay]| of a pair over noise, past its first frame of output.
    template <typename T, std::size_t N, std::size_t Hop>
    double reconstruction_error(const catenae::window_design<T, N>& w) {
        const auto        pair  = catenae::stft<T, N, Hop, 1>{w} | catenae::istft<T, N, Hop, 1>{w};
        const std::size_t delay = N - Hop;
        const auto        in    = analyzer_test::noise<T>(Hop * 40, 17);
        const auto        out   = run_chunked(pair, in, 0, 0);
        double            worst = 0.0;
        for (std::size_t m = delay; m < out.size(); ++m) {
            worst = std::fmax(worst, std::fabs(double(out[m]) - double(in[m - delay])));
        }
        for (std::size_t m = 0; m < delay; ++m) { // silence before the first sample arrives
            worst = std::fmax(worst, std::fabs(double(out[m])));
        }
        return worst;
    }

    /// One window's pair within the floor, its measure printed.
    template <typename T, std::size_t N, std::size_t Hop>
    void expect_reconstructs_by(const catenae::window_design<T, N>& w, const char* name, double floor) {
        const double      error  = reconstruction_error<T, N, Hop>(w);
        const std::size_t length = N;   // a variable: a cast of the parameter itself is useless where
        const std::size_t hop    = Hop; // size_t is unsigned int
        std::printf("[ floor ] %s %s %u/%u pair, worst %.3g\n", std::is_same<T, float>::value ? "float" : "double",
                    name, static_cast<unsigned>(length), static_cast<unsigned>(hop), error);
        EXPECT_LE(error, floor) << name << " " << N << "/" << Hop;
    }

    template <typename T, std::size_t N, std::size_t Hop>
    void expect_reconstructs(double floor) {
        using d = catenae::window_design<T, N>;
        expect_reconstructs_by<T, N, Hop>(d(catenae::window::hann), "hann", floor);
        expect_reconstructs_by<T, N, Hop>(d(catenae::window::sqrt_hann), "sqrt-hann", floor);
        expect_reconstructs_by<T, N, Hop>(d(catenae::window::hamming), "hamming", floor);
        expect_reconstructs_by<T, N, Hop>(d(catenae::window::blackman), "blackman", floor);
        expect_reconstructs_by<T, N, Hop>(d(catenae::window::blackman_harris), "blackman-harris", floor);
        std::vector<T> table(N / 2 + 1);
        const auto k = d::make(catenae::window::kaiser{8.6}, catenae::span<T, N / 2 + 1>(table.data(), table.size()));
        ASSERT_TRUE(k.has_value());
        expect_reconstructs_by<T, N, Hop>(*k, "kaiser", floor);
    }

    // @relation(CAT-STFT-003, scope=function)
    TYPED_TEST(stft, PairReproducesItsInput) {
        using sample = TypeParam;
#if CATENAE_FFT_F64 == CATENAE_FFT_VDSP
        // In double the floor is the back end's (PLAN.md section 5.2): vDSP measures at most
        // 4.64e-7 in float and 1.44e-15 in double, both Blackman-Harris at 512/256, on Apple
        // Silicon (CI run 46282687831); float keeps the card's bound, and double's is its measure
        // with the card's margin.
        const double bound = std::is_same<sample, float>::value ? 6e-7 : 2e-15;
#else
        const double bound = std::is_same<sample, float>::value ? 6e-7 : 1.2e-15; // the card's, with margin
#endif
        if constexpr (catenae::fft_accepts_constant<sample>(16)) { // CMSIS-DSP's shortest is 32
            expect_reconstructs<sample, 16, 8>(bound);
        }
        expect_reconstructs<sample, 512, 256>(bound);
        expect_reconstructs<sample, 512, 128>(bound);
        expect_reconstructs<sample, 512, 64>(bound);
        // 9.5's region without its gate: 1:1, in groups of the hop, N - Hop frames late; in
        // steady<> frame-synchronous, Hop - 1 frames later still.
        constexpr auto pair = catenae::stft<sample, 512, 128, 1>{catenae::window::hann}
                              | catenae::istft<sample, 512, 128, 1>{catenae::window::hann};
        using pair_t = decltype(pair);
        static_assert(pair_t::rate_ratio == (catenae::ratio{1, 1}) && pair_t::input_group == 128
                          && !pair_t::is_frame_synchronous,
                      "1/128 then 128/1, exact in whole hops");
        static_assert(pair_t::exact_latency == (catenae::ratio{384, 1}), "N - Hop");
        const auto steady_pair = catenae::chain(catenae::steady{pair});
        using steady_t         = decltype(steady_pair);
        static_assert(steady_t::is_frame_synchronous && steady_t::exact_latency == (catenae::ratio{511, 1}),
                      "127 frames later, and it says so");
        EXPECT_TRUE(catenae_test::chunking_is_bit_exact(pair));
        EXPECT_TRUE(catenae_test::chunking_is_bit_exact(steady_pair));
        // The tails: after the chain's exact tail of zeros, silence exactly. It composes the
        // stft's N - 1 with the frames that bring the istft's N/Hop - 1 zero frames, at most a
        // hop's 127 more than their 3 x 128.
        const std::size_t tail = pair.tail_frames();
        EXPECT_EQ(tail, 511u + 3u * 128u + 127u);
        std::vector<sample> in = analyzer_test::noise<sample>(128 * 6, 23);
        in.resize(in.size() + (tail + 127) / 128 * 128 + 128 * 2, sample{0});
        const auto        out   = run_chunked(pair, in, 0, 0);
        const std::size_t quiet = 128 * 6 + tail;
        for (std::size_t m = quiet; m < out.size(); ++m) {
            ASSERT_EQ(out[m], sample{0}) << m;
        }
    }

    // ---- the fixed-point profiles (D38, D47) ----

    /// Full-scale noise in a fixed format's raw integers.
    template <typename I>
    std::vector<I> fixed_noise(std::size_t n, std::uint32_t seed) {
        std::vector<I> x(n);
        std::uint32_t  s = seed;
        for (I& v : x) {
            s ^= s << 13u;
            s ^= s >> 17u;
            s ^= s << 5u;
            v = static_cast<I>(static_cast<std::int32_t>(sizeof(I) == 2u ? (s >> 16u) - 32768u : s - 2147483648u));
        }
        return x;
    }

    /// x w rounded once, half up, in the format: the card's product, written out.
    template <typename I>
    I rounded_product(I x, I w) {
        const int          f    = sizeof(I) == 2u ? 15 : 31;
        const std::int64_t half = sizeof(I) == 2u ? 16384 : 1073741824;
        return static_cast<I>(catenae::detail::shift_right(std::int64_t{x} * std::int64_t{w} + half, f));
    }

    /// The forward of each hop's window in a fixed format, written out.
    template <typename S, std::size_t N, std::size_t Hop, std::size_t Ch>
    std::vector<catenae::complex<catenae::storage_t<S>>>
    expected_fixed_frames(const std::vector<catenae::storage_t<S>>& x, const catenae::window_design<S, N>& w) {
        using raw                                      = catenae::storage_t<S>;
        constexpr std::size_t                   bins   = N / 2 + 1;
        const std::size_t                       frames = x.size() / Ch;
        std::vector<catenae::complex<raw>>      out;
        std::array<catenae::complex<raw>, bins> f{};
        for (std::size_t end = Hop; end <= frames; end += Hop) {
            for (std::size_t c = 0; c < Ch; ++c) {
                const auto at = [&](std::size_t n) {
                    const auto i = static_cast<std::ptrdiff_t>(end) - static_cast<std::ptrdiff_t>(N)
                                   + static_cast<std::ptrdiff_t>(n);
                    return i < 0 ? raw{0} : x[std::size_t(i) * Ch + c];
                };
                for (std::size_t n = 0; n < N / 2; ++n) {
                    f[n] = {rounded_product(at(2 * n), w[2 * n]), rounded_product(at(2 * n + 1), w[2 * n + 1])};
                }
                f[N / 2] = {raw{0}, raw{0}};
                catenae_test::fft_forward<S, N>(f);
                out.insert(out.end(), f.begin(), f.end());
            }
        }
        return out;
    }

    template <typename S>
    void expect_fixed_frames() {
        constexpr std::size_t n  = 64;
        constexpr std::size_t hp = 16;
        constexpr std::size_t ch = 2;
        using stage_t            = catenae::stft<S, n, hp, ch>;
        const stage_t stage{catenae::window::hann};
        const auto    in       = fixed_noise<catenae::storage_t<S>>(ch * (hp * 23 + 5), 3);
        const auto    expected = expected_fixed_frames<S, n, hp, ch>(in, stage.window());
        for (const std::size_t largest : {std::size_t{0}, std::size_t{1}, std::size_t{7}, hp, 3 * hp}) {
            const auto got = run_chunked(stage, in, largest, 9);
            ASSERT_EQ(got.size(), expected.size()) << largest;
            EXPECT_EQ(std::memcmp(got.data(), expected.data(), got.size() * sizeof(got[0])), 0) << largest;
        }
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 400));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage, 400));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true));
        EXPECT_TRUE(catenae_test::chunking_is_bit_exact(stage, 400));
    }

    // In q15 and q31 each frame is the forward of its segment's
    // samples times w, each product rounded once, bit for bit in any chunking.
    // @relation(CAT-STFT-001, CAT-STFT-005, scope=function)
    TEST(stft_fixed, FramesAreTheWindowsForward) {
        expect_fixed_frames<catenae::q15>();
        expect_fixed_frames<catenae::q31>();
        // The forward's scratch is in the stage's workspace: on the own engines q15's, N/2
        // complex<int32_t>, while q31 transforms in place; on a back end what it names.
        using scratch15 = catenae::fft_plan<catenae::q15>::scratch_type;
        static_assert(sizeof(catenae::stft<catenae::q15, 512, 128, 1>::workspace)
                          == catenae::fft_scratch_size<catenae::q15>(512) * sizeof(scratch15),
                      "");
        static_assert(std::is_same<catenae::stft<catenae::q31, 512, 128, 1>::workspace, catenae::no_workspace>::value
                          == (catenae::fft_scratch_size<catenae::q31>(512) == 0u),
                      "");
#if CATENAE_TEST_OWN_FFT_Q15
        static_assert(catenae::fft_scratch_size<catenae::q15>(512) * sizeof(scratch15) == 256 * 8, "");
#endif
    }

    // In q31 istft is bit for bit in any chunking.
    // @relation(CAT-STFT-002, CAT-STFT-005, scope=function)
    TEST(stft_fixed, Q31SamplesAreBitExactInAnyChunking) {
        constexpr std::size_t                        n  = 64;
        constexpr std::size_t                        hp = 16;
        const catenae::istft<catenae::q31, n, hp, 2> stage{catenae::window::hann};
        std::vector<catenae::complex<std::int32_t>>  in(2 * (n / 2 + 1) * 19);
        const auto                                   raw = fixed_noise<std::int32_t>(2 * in.size(), 5);
        std::memcpy(in.data(), raw.data(), raw.size() * sizeof(raw[0]));
        const auto whole = run_chunked(stage, in, 0, 0);
        for (const std::size_t largest : {std::size_t{1}, std::size_t{4}}) {
            const auto got = run_chunked(stage, in, largest, 11);
            ASSERT_EQ(got.size(), whole.size()) << largest;
            EXPECT_EQ(std::memcmp(got.data(), whole.data(), got.size() * sizeof(got[0])), 0) << largest;
        }
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 200));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage, 200));
        EXPECT_TRUE(catenae_test::chunking_is_bit_exact(stage, 200));
        static_assert(catenae::istft<catenae::q31, 512, 128, 1>::guard_bits == 2
                          && catenae::istft<catenae::q31, 512, 256, 1>::guard_bits == 1,
                      "log2(N / Hop) guard bits");
        // The floating state holds only its sums and divisors; q31's a shift for each divisor too.
        static_assert(sizeof(catenae::istft<float, 512, 128, 1>::state) == (512 + 128) * sizeof(float), "");
        static_assert(
            sizeof(catenae::istft<catenae::q31, 512, 128, 1>::state) == (512 + 128 + 128) * sizeof(std::int32_t), "");
    }

    /// The rms of y[m] - x[m - delay] of a q31 pair over full-scale noise, in dBFS, past its first
    /// frame of output; and the largest, in LSB.
    struct fixed_floor {
        double dbfs;
        double max_lsb;
    };

    template <std::size_t N, std::size_t Hop>
    fixed_floor q31_pair_floor(const catenae::window_design<catenae::q31, N>& w) {
        const auto        pair = catenae::stft<catenae::q31, N, Hop, 1>{w} | catenae::istft<catenae::q31, N, Hop, 1>{w};
        const std::size_t delay = N - Hop;
        const auto        in    = fixed_noise<std::int32_t>(N * 8 + delay, 29);
        const auto        out   = run_chunked(pair, in, 0, 0);
        double            sum   = 0.0;
        double            worst = 0.0;
        for (std::size_t m = N + delay; m < out.size(); ++m) {
            const double d = static_cast<double>(out[m]) - static_cast<double>(in[m - delay]);
            sum += d * d;
            worst = std::fmax(worst, std::fabs(d));
        }
        const double count = static_cast<double>(out.size() - N - delay);
        return {10.0 * std::log10(sum / count) - 20.0 * std::log10(2147483648.0), worst};
    }

    template <std::size_t N, std::size_t Hop>
    void expect_q31_floor(double bound) {
        using d             = catenae::window_design<catenae::q31, N>;
        const char* names[] = {"hann", "sqrt-hann", "hamming", "blackman", "blackman-harris", "kaiser 8.6"};
        std::array<std::int32_t, N / 2 + 1> table{};
        const d                             windows[] = {d(catenae::window::hann),
                                                         d(catenae::window::sqrt_hann),
                                                         d(catenae::window::hamming),
                                                         d(catenae::window::blackman),
                                                         d(catenae::window::blackman_harris),
                                                         *d::make(catenae::window::kaiser{8.6}, catenae::span<std::int32_t, N / 2 + 1>(table))};
        const std::size_t                   length = N;   // a variable: a cast of the parameter itself is useless where
        const std::size_t                   hop    = Hop; // size_t is unsigned int
        for (std::size_t i = 0; i < 6; ++i) {
            const fixed_floor f = q31_pair_floor<N, Hop>(windows[i]);
            std::printf("[ floor ] q31 stft | istft N=%u Hop=%u %s %.1f dBFS rms, %.0f LSB at most\n",
                        static_cast<unsigned>(length), static_cast<unsigned>(hop), names[i], f.dbfs, f.max_lsb);
            EXPECT_LT(f.dbfs, bound) << names[i] << " " << N << "/" << Hop;
        }
    }

    // The q31 pair reproduces its input N - Hop frames later
    // within its floor per length, every window and hop alike.
    // @relation(CAT-STFT-003, CAT-STFT-005, scope=function)
    TEST(stft_fixed, Q31PairFloorPerLength) {
#if CATENAE_FFT_Q31 == CATENAE_FFT_CMSIS
        // The floor is the back end's (PLAN.md section 5.2): CMSIS-DSP has no block-floating
        // inverse, so the pair is fixed scaling both ways, and its kernels are the core's. Over the
        // six windows the M55's Helium build, its inverse's spectrum halved first, measures -117.3
        // to -117.7, -112.0 to -116.8, -117.2 to -117.6 and -117.7 to -118.3 dBFS at 256/64,
        // 512/256, 512/128 and 512/64, the M33's scalar build -118.4 to -120.5, -114.6 to -120.0,
        // -121.1 to -122.6 and -123.4 to -124.6; each bound is the worse less 6 dB. Both legs
        // stop at N = 4096, so no longer frame is measured.
        expect_q31_floor<256, 64>(-111.0);
        expect_q31_floor<512, 256>(-106.0);
        expect_q31_floor<512, 128>(-111.0);
        expect_q31_floor<512, 64>(-111.5);
#else
        // x86-64 measures -163.2 to -168.5, -156.2 to -159.3, -147.7 to -153.1, -153.2 to -156.0,
        // -156.1 to -158.9, -150.5 to -153.0 and -144.4 to -147.2 dBFS over the six windows: the
        // bounds are each geometry's worst less 6 dB, twice its noise amplitude. Integer
        // arithmetic, so every target measures the same.
        expect_q31_floor<16, 8>(-157.0);
        expect_q31_floor<256, 64>(-150.0);
        expect_q31_floor<512, 256>(-141.5);
        expect_q31_floor<512, 128>(-147.0);
        expect_q31_floor<512, 64>(-150.0);
#if CATENAE_TEST_MAX_FFT_N >= 8192 // the M55's code region holds no more q31 constants beside the battery
        expect_q31_floor<1024, 256>(-144.5);
        expect_q31_floor<4096, 1024>(-138.0);
#endif
#endif
    }

#if CATENAE_FFT_Q31 != CATENAE_FFT_CMSIS // its frame of 16 is shorter than CMSIS-DSP's shortest FFT
    // A phase whose sum of squared windows is below
    // 2^(g - 31), which only a caller's table can make, is not reconstructed: its samples come out
    // zero, or at full scale where the overlap-add holds anything.
    // @relation(CAT-STFT-006, scope=function)
    TEST(stft_fixed, Q31PhaseOfTinyWindowsSaturatesOrVanishes) {
        using d = catenae::window_design<catenae::q31, 16>;
        constexpr std::array<std::int32_t, 9> half{0,       1,       1 << 30, 1 << 30,   32768,
                                                   1 << 30, 1 << 30, 1 << 30, 2147483647};
        const d                               w = d::from_table(catenae::table_view<std::int32_t, 9>(half));
        // Hop 8: phase 4 holds w[4] and w[12], both 32768 = 2^-16; the sum of squares 2^-31 is below
        // 2^(1 - 31).
        const auto pair = catenae::stft<catenae::q31, 16, 8, 1>{w} | catenae::istft<catenae::q31, 16, 8, 1>{w};
        const auto in   = fixed_noise<std::int32_t>(16 * 20, 31);
        const auto out  = run_chunked(pair, in, 0, 0);
        for (std::size_t m = 8 + 8 + 4; m < out.size(); m += 8) { // phase 4, past the first frame
            const std::int32_t y = out[m];
            EXPECT_TRUE(y == 0 || y == 2147483647 || y == -2147483647) << m << ": " << y;
            EXPECT_GT(std::abs(static_cast<double>(in[m - 8])), 65536.0) << "the input there is not silence";
        }
        // Its neighbours, whose windows are 2^-1, reconstruct.
        for (std::size_t m = 8 + 8 + 3; m < out.size(); m += 8) {
            EXPECT_LT(std::abs(static_cast<double>(out[m]) - static_cast<double>(in[m - 8])), 64.0) << m;
        }
    }

#endif

} // namespace
