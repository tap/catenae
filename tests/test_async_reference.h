/// @file test_async_reference.h
/// @brief The asynchronous converter's banks and resampler against SampleRateTap's
/// (CAT-ASYNC-BANK-001, CAT-ASYNC-RESAMPLER-001): the input the fingerprints were made over, the
/// resampler run as the generator runs it, and the checks every bank's battery makes
/// (tests/test_async_<bank>.cpp, one a bank).
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_TESTS_TEST_ASYNC_REFERENCE_H
#define CATENAE_TESTS_TEST_ASYNC_REFERENCE_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "async_fingerprints.h"
#include "catenae/async_bank.h"
#include "catenae/detail/async_resampler.h"
#include "catenae/detail/convert.h"
#include "catenae/sample_format.h"

namespace catenae_test {
    namespace async_reference {

        /// The generator's geometry (tools/reference/srt_async_fingerprints.cpp).
        constexpr std::size_t in_frames     = 1024;
        constexpr std::size_t out_frames    = 256;
        constexpr std::size_t chunk         = 16;
        constexpr double      deviations[2] = {5e-3, -5e-3};

        /// xorshift32 from the generator's seed.
        inline std::uint32_t next(std::uint32_t& s) noexcept {
            s ^= s << 13u;
            s ^= s >> 17u;
            s ^= s << 5u;
            return s;
        }

        /// The generator's input in the words of `V`, `ch` channels interleaved: half of full
        /// scale, the floating values multiples of 2^-24.
        template <typename V>
        std::vector<V> input(std::size_t ch) {
            std::vector<V> v(in_frames * ch);
            std::uint32_t  s = 0x2545f491u;
            for (V& x : v) {
                const std::uint32_t r = next(s);
                if constexpr (std::is_floating_point<V>::value) {
                    x = static_cast<V>(static_cast<double>(static_cast<std::int32_t>(r >> 8u) - (1 << 23))
                                       / 16777216.0);
                }
                else if constexpr (std::is_same<V, std::int32_t>::value) {
                    x = static_cast<std::int32_t>(r >> 1u) - (1 << 30);
                }
                else {
                    x = static_cast<std::int16_t>(static_cast<std::int32_t>(r >> 17u) - (1 << 14));
                }
            }
            return v;
        }

        /// FNV-1a-64, one word a step (the generator's).
        template <typename V>
        std::uint64_t fnv1a64(const V* data, std::size_t count) {
            using bits      = std::conditional_t<sizeof(V) == 8u, std::uint64_t,
                                                 std::conditional_t<sizeof(V) == 4u, std::uint32_t, std::uint16_t>>;
            std::uint64_t h = 0xcbf29ce484222325u;
            for (std::size_t i = 0; i < count; ++i) {
                bits b = 0;
                std::memcpy(&b, &data[i], sizeof b);
                h ^= b;
                h *= 0x100000001b3u;
            }
            return h;
        }

        /// A deviation as the resampler's signed Q0.64 step, converted as SampleRateTap converts.
        inline std::int64_t step_of(double eps) noexcept {
            return static_cast<std::int64_t>(eps * 0x1p64);
        }

        /// What a run made, and the slips it took each way.
        template <typename V>
        struct run_result {
            std::vector<V> out;
            std::size_t    forward;  ///< frames whose step wrapped past 1
            std::size_t    backward; ///< frames whose step wrapped below 0
        };

        /// The resampler over `Bank` in S, `Ch` channels: primed from rest, then the generator's
        /// blocks (64, 37, 1, 100) to out_frames, or `block` frames at a time when it is not 0.
        template <typename Bank, typename S, std::size_t Ch, std::size_t Chunk = chunk>
        run_result<catenae::storage_t<S>> run(double eps, std::size_t block = 0) {
            using value     = catenae::storage_t<S>;
            using resampler = catenae::detail::async_resampler<value, Ch, Bank::phases, Bank::taps, Chunk>;
            static typename resampler::state st; // plain storage, too large for some stacks
            std::memset(&st, 0x5a, sizeof st);
            resampler::reset(st);
            const std::vector<value> in   = input<value>(Ch);
            std::size_t              read = 0;
            const auto               pop  = [&](value* dst, std::size_t most) noexcept {
                const std::size_t n = std::min(most, in_frames - read);
                std::memcpy(dst, in.data() + read * Ch, n * Ch * sizeof(value));
                read += n;
                return n;
            };
            run_result<value> r{std::vector<value>(out_frames * Ch), 0, 0};
            EXPECT_TRUE(resampler::prime(st, pop));
            const auto* const     table     = Bank::template table<S>().data();
            constexpr std::size_t blocks[4] = {64, 37, 1, 100};
            const std::int64_t    step      = step_of(eps);
            std::size_t           done      = 0;
            for (std::size_t b = 0; done < out_frames; ++b) {
                const std::size_t   want  = std::min(block != 0 ? block : blocks[b % 4], out_frames - done);
                const std::uint64_t phase = st.phase;
                const std::size_t   made  = resampler::process(st, table, r.out.data() + done * Ch, want, step, pop);
                EXPECT_EQ(made, want);
                // Count the slips the frames took: the phase's wraps over the call.
                const std::uint64_t moved = phase + static_cast<std::uint64_t>(step) * want;
                if (step >= 0 && moved < phase) {
                    ++r.forward;
                }
                if (step < 0 && moved > phase) {
                    ++r.backward;
                }
                done += made;
            }
            return r;
        }

        /// The largest difference between two runs' values.
        template <typename A, typename B>
        double max_difference(const std::vector<A>& a, const B* b, std::size_t n) {
            double most = 0.0;
            for (std::size_t i = 0; i < n; ++i) {
                most = std::max(most, std::fabs(static_cast<double>(a[i]) - static_cast<double>(b[i])));
            }
            return most;
        }

        /// The tables' hashes against SampleRateTap's, and the last row against row 0 in each.
        template <typename Bank>
        void check_tables(std::size_t index) {
            const table_row& want = k_tables[index];
            const auto       f64  = Bank::template table<double>();
            const auto       f32  = Bank::template table<float>();
            const auto       q15  = Bank::template table<catenae::q15>();
            const auto       q31  = Bank::template table<catenae::q31>();
            EXPECT_EQ(fnv1a64(f64.data(), f64.size()), want.f64);
            EXPECT_EQ(fnv1a64(f32.data(), f32.size()), want.f32);
            EXPECT_EQ(fnv1a64(q15.data(), q15.size()), want.q15);
            EXPECT_EQ(fnv1a64(q31.data(), q31.size()), want.q31);
            EXPECT_TRUE(catenae::detail::async_table_ok(f64.data(), Bank::phases, Bank::taps));
            EXPECT_TRUE(catenae::detail::async_table_ok(f32.data(), Bank::phases, Bank::taps));
            EXPECT_TRUE(catenae::detail::async_table_ok(q15.data(), Bank::phases, Bank::taps));
            EXPECT_TRUE(catenae::detail::async_table_ok(q31.data(), Bank::phases, Bank::taps));
        }

        /// Each fixed row sums to its double row's scaled sum, rounded; each float row to 1 within
        /// `float_tolerance`.
        template <typename Bank>
        void check_row_sums(double float_tolerance) {
            const auto f64   = Bank::template table<double>();
            const auto f32   = Bank::template table<float>();
            const auto q15   = Bank::template table<catenae::q15>();
            const auto q31   = Bank::template table<catenae::q31>();
            double     worst = 0.0;
            for (std::size_t p = 0; p < Bank::phases; ++p) {
                double       exact15 = 0.0;
                double       exact31 = 0.0;
                double       sum32   = 0.0;
                std::int64_t sum15   = 0;
                std::int64_t sum31   = 0;
                for (std::size_t t = 0; t < Bank::taps; ++t) {
                    const std::size_t i = p * Bank::taps + t;
                    exact15 += f64[i] * catenae::sample_traits<std::int16_t>::coeff_scale;
                    exact31 += f64[i] * catenae::sample_traits<std::int32_t>::coeff_scale;
                    sum32 += static_cast<double>(f32[i]);
                    sum15 += q15[i];
                    sum31 += q31[i];
                }
                EXPECT_EQ(sum15, catenae::detail::round_sat<std::int64_t>(exact15)) << "row " << p;
                EXPECT_EQ(sum31, catenae::detail::round_sat<std::int64_t>(exact31)) << "row " << p;
                worst = std::max(worst, std::fabs(sum32 - 1.0));
            }
            std::printf("[ measured ] float row sums within %.3g of 1\n", worst);
            EXPECT_LE(worst, float_tolerance);
        }

        /// The resampler against SampleRateTap's: fixed point bit for bit, float and double within
        /// `float_tolerance` and `double_tolerance` of its float output, a slip each way.
        template <typename Bank>
        void check_resampler(std::size_t index, double float_tolerance, double double_tolerance) {
            for (std::size_t d = 0; d < 2; ++d) {
                const double         eps  = deviations[d];
                const resampled_row& want = k_resampled[index][d];
                const auto           a    = run<Bank, catenae::q15, 1>(eps);
                const auto           b    = run<Bank, catenae::q15, 2>(eps);
                const auto           c    = run<Bank, catenae::q31, 1>(eps);
                const auto           e    = run<Bank, catenae::q31, 2>(eps);
                EXPECT_EQ(fnv1a64(a.out.data(), a.out.size()), want.q15_mono) << "eps " << eps;
                EXPECT_EQ(fnv1a64(b.out.data(), b.out.size()), want.q15_stereo) << "eps " << eps;
                EXPECT_EQ(fnv1a64(c.out.data(), c.out.size()), want.q31_mono) << "eps " << eps;
                EXPECT_EQ(fnv1a64(e.out.data(), e.out.size()), want.q31_stereo) << "eps " << eps;
                EXPECT_GE(d == 0 ? b.forward : b.backward, 1u) << "eps " << eps;
                EXPECT_EQ(d == 0 ? b.backward : b.forward, 0u) << "eps " << eps;
                const auto   f  = run<Bank, float, 2>(eps);
                const auto   g  = run<Bank, double, 2>(eps);
                const double ef = max_difference(f.out, k_resampled_f32[index][d], out_frames * 2);
                const double eg = max_difference(g.out, k_resampled_f32[index][d], out_frames * 2);
                std::printf("[ measured ] eps %+g: float within %.3g, double within %.3g of SampleRateTap's float\n",
                            eps, ef, eg);
                EXPECT_LE(ef, float_tolerance) << "eps " << eps;
                EXPECT_LE(eg, double_tolerance) << "eps " << eps;
            }
        }

    } // namespace async_reference
} // namespace catenae_test

#endif // CATENAE_TESTS_TEST_ASYNC_REFERENCE_H
