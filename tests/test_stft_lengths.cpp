/// @file test_stft_lengths.cpp
/// @brief The STFT and its inverse at segments of the FFT's set (include/catenae/stft.h).
//
// Copyright 2026 Timothy Place
//
// The geometries the design names, 960 by hops of 480, 320 and 240, 480 by 240, 320 by 160 and
// 1920 by 480, in float and double where this build's engine takes the segment as a constant:
// 10 and 20 ms at 48 kHz, and 10 and 20 ms at 16 kHz.

#include <cstddef>
#include <cstring>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "analyzer_support.h"
#include "catenae/chain.h"
#include "catenae/fft.h"
#include "catenae/steady.h"
#include "catenae/stft.h"
#include "catenae/window.h"
#include "catenae_test/fft_engines.h"
#include "catenae_test/harness.h"
#include "stft_support.h"

// The longest FFT the image runs: 2^20 hosted, 65536 under Hexagon's emulator, 4096 on the
// bare-metal legs (tests/CMakeLists.txt).
#ifndef CATENAE_TEST_MAX_FFT_N
#define CATENAE_TEST_MAX_FFT_N 1048576
#endif

namespace {

    constexpr std::size_t max_n = CATENAE_TEST_MAX_FFT_N;

    /// A bare-metal leg: its segments end at 960 in both formats and 1920 in float, as the FFT's.
    constexpr bool bare_metal = max_n < 8192u;

    /// Whether this leg runs an STFT of format S at segment N.
    template <typename S, std::size_t N>
    constexpr bool runs() noexcept {
        return catenae::fft_accepts_constant<S>(N) && N <= max_n
               && (!bare_metal || N <= 960u || (std::is_same<S, float>::value && N == 1920u));
    }

    template <typename T>
    class stft_set : public ::testing::Test {};

    using floating = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(stft_set, floating, );

    using stft_test::expect_reconstructs;
    using stft_test::expected_frames;
    using stft_test::expected_samples;
    using stft_test::run_split;

    /// One geometry's analysis: its numbers, and its frames bit for bit in any split into calls.
    template <typename S, std::size_t N, std::size_t Hop>
    void expect_frames(int& ran) {
        if constexpr (runs<S, N>()) {
            constexpr std::size_t ch = 2;
            using stage_t            = catenae::stft<S, N, Hop, ch>;
            static_assert(stage_t::rate_ratio == (catenae::ratio{1, Hop}) && stage_t::input_group == Hop,
                          "a frame a hop");
            static_assert(stage_t::max_shortfall == (catenae::ratio{Hop - 1, Hop})
                              && stage_t::max_lead == (catenae::ratio{0, 1}),
                          "behind by under a frame, never ahead");
            static_assert(stage_t::exact_latency == (catenae::ratio{N / Hop - 1, 1}), "(N - Hop) / Hop of its frames");
            static_assert(stage_t::bins == N / 2 + 1, "N/2 + 1 bins a channel");
            const stage_t stage{catenae::window::hann};
            const auto    in       = analyzer_test::noise<S>(ch * (Hop * (N / Hop + 5) + 7), 3);
            const auto    expected = expected_frames<S, N, Hop, ch>(in, stage.window());
            for (const std::size_t largest : {std::size_t{0}, std::size_t{1}, std::size_t{7}, Hop, 3 * Hop}) {
                const auto got = run_split(stage, in, largest, 9);
                ASSERT_EQ(got.size(), expected.size()) << N << "/" << Hop << " " << largest;
                EXPECT_EQ(std::memcmp(got.data(), expected.data(), got.size() * sizeof(got[0])), 0)
                    << N << "/" << Hop << " " << largest;
            }
            EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 4 * N));
            EXPECT_TRUE(catenae_test::counts_are_exact(stage, 4 * N));
            EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true, 16));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage, 4 * N));
            ++ran;
        }
    }

    // Each frame at a segment of the set is the forward of its last N samples times the window,
    // bit for bit in any split into calls, with the numbers a power of two's has.
    // @relation(CAT-STFT-001, scope=function)
    TYPED_TEST(stft_set, FramesAreTheWindowsForward) {
        using sample = TypeParam;
        int ran      = 0;
        expect_frames<sample, 960, 480>(ran);
        expect_frames<sample, 960, 320>(ran);
        expect_frames<sample, 960, 240>(ran);
        expect_frames<sample, 480, 240>(ran);
        expect_frames<sample, 320, 160>(ran);
        expect_frames<sample, 1920, 480>(ran);
#if CATENAE_TEST_OWN_FFT_F32 && CATENAE_TEST_OWN_FFT_F64
        EXPECT_EQ(ran, bare_metal ? (std::is_same<sample, float>::value ? 6 : 5) : 6);
#endif
    }

    /// One geometry's synthesis: its numbers, and its samples bit for bit in any split into calls.
    template <typename S, std::size_t N, std::size_t Hop>
    void expect_samples(int& ran) {
        if constexpr (runs<S, N>()) {
            constexpr std::size_t ch = 2;
            using stage_t            = catenae::istft<S, N, Hop, ch>;
            static_assert(stage_t::rate_ratio == (catenae::ratio{Hop, 1}) && stage_t::input_group == 1
                              && stage_t::output_quantum == Hop,
                          "a hop of samples a frame");
            static_assert(stage_t::guard_bits == 0, "guard bits are q31's");
            static_assert(sizeof(typename stage_t::state) == (ch * N + Hop) * sizeof(S), "its sums and divisors");
            const stage_t stage{catenae::window::hann};
            // Spectra of any values: the least-squares signal of a modified spectrum.
            constexpr std::size_t            frames  = N / Hop + 6;
            const auto                       spectra = analyzer_test::noise<S>(2 * ch * (N / 2 + 1) * frames, 5);
            std::vector<catenae::complex<S>> in(spectra.size() / 2);
            std::memcpy(in.data(), spectra.data(), spectra.size() * sizeof(S));
            const auto expected = expected_samples<S, N, Hop, ch>(in, stage.window());
            for (const std::size_t largest : {std::size_t{0}, std::size_t{1}, std::size_t{4}}) {
                const auto got = run_split(stage, in, largest, 11);
                ASSERT_EQ(got.size(), expected.size()) << N << "/" << Hop << " " << largest;
                EXPECT_EQ(std::memcmp(got.data(), expected.data(), got.size() * sizeof(got[0])), 0)
                    << N << "/" << Hop << " " << largest;
            }
            EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, frames));
            EXPECT_TRUE(catenae_test::counts_are_exact(stage, frames));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage, frames));
            ++ran;
        }
    }

    // Each sample at a segment of the set is the overlap-add of each inverse times the window,
    // divided by its sum of squared windows times 2/N, that factor rounded once.
    // @relation(CAT-STFT-002, scope=function)
    TYPED_TEST(stft_set, SamplesAreTheLeastSquaresOverlapAdd) {
        using sample = TypeParam;
        int ran      = 0;
        expect_samples<sample, 960, 480>(ran);
        expect_samples<sample, 960, 320>(ran);
        expect_samples<sample, 960, 240>(ran);
        expect_samples<sample, 480, 240>(ran);
        expect_samples<sample, 320, 160>(ran);
        expect_samples<sample, 1920, 480>(ran);
#if CATENAE_TEST_OWN_FFT_F32 && CATENAE_TEST_OWN_FFT_F64
        EXPECT_EQ(ran, bare_metal ? (std::is_same<sample, float>::value ? 6 : 5) : 6);
#endif
    }

    /// One geometry's pair: within its floor under every window, its latency N - Hop, its
    /// any split into calls bit exact bare and in steady<>, and silence exactly after its tail.
    template <typename S, std::size_t N, std::size_t Hop>
    void expect_pair(double floor, int& ran) {
        if constexpr (runs<S, N>()) {
            expect_reconstructs<S, N, Hop>(floor);
            constexpr auto pair = catenae::stft<S, N, Hop, 1>{catenae::window::hann}
                                  | catenae::istft<S, N, Hop, 1>{catenae::window::hann};
            using pair_t = decltype(pair);
            static_assert(pair_t::rate_ratio == (catenae::ratio{1, 1}) && pair_t::input_group == Hop
                              && !pair_t::is_frame_synchronous,
                          "1/Hop then Hop/1, exact in whole hops");
            static_assert(pair_t::exact_latency == (catenae::ratio{N - Hop, 1}), "N - Hop");
            const auto steady_pair = catenae::chain(catenae::steady{pair});
            using steady_t         = decltype(steady_pair);
            static_assert(steady_t::is_frame_synchronous && steady_t::exact_latency == (catenae::ratio{N - 1, 1}),
                          "Hop - 1 frames later, and it says so");
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(pair, 4 * N));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(steady_pair, 4 * N));
            // The stft's N - 1, then the frames that bring the istft's N/Hop - 1 zero frames, at
            // most a hop's Hop - 1 more than their (N/Hop - 1) Hop.
            const std::size_t tail = pair.tail_frames();
            EXPECT_EQ(tail, (N - 1) + (N / Hop - 1) * Hop + (Hop - 1)) << N << "/" << Hop;
            std::vector<S> in = analyzer_test::noise<S>(Hop * 6, 23);
            in.resize(in.size() + (tail + Hop - 1) / Hop * Hop + Hop * 2, S{0});
            const auto        out   = run_split(pair, in, 0, 0);
            const std::size_t quiet = Hop * 6 + tail;
            for (std::size_t m = quiet; m < out.size(); ++m) {
                ASSERT_EQ(out[m], S{0}) << N << "/" << Hop << " " << m;
            }
            ++ran;
        }
    }

    // The pair at a segment of the set gives back its input N - Hop frames later within its
    // floor under every window, a hop of a third included; and silence exactly after its tail.
    // @relation(CAT-STFT-003, scope=function)
    TYPED_TEST(stft_set, PairReproducesItsInput) {
        using sample       = TypeParam;
        const double bound = std::is_same<sample, float>::value ? 6e-7 : 1.2e-15;
        int          ran   = 0;
        expect_pair<sample, 960, 480>(bound, ran);
        expect_pair<sample, 960, 320>(bound, ran);
        expect_pair<sample, 960, 240>(bound, ran);
        expect_pair<sample, 480, 240>(bound, ran);
        expect_pair<sample, 320, 160>(bound, ran);
        expect_pair<sample, 1920, 480>(bound, ran);
#if CATENAE_TEST_OWN_FFT_F32 && CATENAE_TEST_OWN_FFT_F64
        EXPECT_EQ(ran, bare_metal ? (std::is_same<sample, float>::value ? 6 : 5) : 6);
#endif
    }

    // A segment the STFT takes is one the format's engine takes as a constant and a window of
    // it: at 960 a hop of 480, 320 or 240 and not 500 or 960; in fixed point no length of the set.
    // @relation(CAT-STFT-004, scope=function)
    TEST(stft_set, TheGeometryIsTheFormatsAndTheHops) {
        using catenae::detail::stft_geometry;
#if CATENAE_TEST_OWN_FFT_F32
        static_assert(stft_geometry<float, 960, 480>() && stft_geometry<float, 960, 320>()
                          && stft_geometry<float, 960, 240>() && stft_geometry<float, 15360, 3840>(),
                      "the set's segments, a hop of a third among them");
        static_assert(!stft_geometry<float, 960, 500>() && !stft_geometry<float, 960, 960>()
                          && !stft_geometry<float, 968, 484>() && !stft_geometry<float, 30720, 7680>(),
                      "a hop that does not divide, a hop of the whole, a length outside the set, past the constants");
#else
        static_assert(!stft_geometry<float, 960, 480>(), "a back end takes the powers of two alone");
#endif
#if CATENAE_TEST_OWN_FFT_F64
        static_assert(stft_geometry<double, 320, 160>() && stft_geometry<double, 1920, 480>(), "double's too");
#endif
        static_assert(!stft_geometry<catenae::q15, 960, 480>() && !stft_geometry<catenae::q31, 960, 480>()
                          && stft_geometry<catenae::q31, 1024, 256>(),
                      "fixed point keeps the powers of two");
        SUCCEED();
    }

} // namespace
