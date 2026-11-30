/// @file test_rational_reference.h
/// @brief rational's stages against SampleRateTap's (CAT-RESAMPLE-005): the input the
/// fingerprints were made over, each stage run from rest, and the checks every profile's
/// battery makes (tests/test_rational_reference_*.cpp, one per profile).
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_TESTS_TEST_RATIONAL_REFERENCE_H
#define CATENAE_TESTS_TEST_RATIONAL_REFERENCE_H

#include <algorithm>
#include <cinttypes>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/resample.h"
#include "rational_fingerprints.h"

namespace catenae_test {
    namespace rational_reference {

        /// The generator's geometry (tools/reference/srt_rational_fingerprints.cpp).
        constexpr std::size_t frames   = 240;
        constexpr std::size_t channels = 2;

        /// xorshift32 from the generator's seed.
        inline std::uint32_t next(std::uint32_t& s) noexcept {
            s ^= s << 13u;
            s ^= s >> 17u;
            s ^= s << 5u;
            return s;
        }

        /// The generator's input in the words of `V`: half of full scale, double's values multiples
        /// of 2^-24 (float holds them exactly), Q31's the top 31 bits less 2^30, Q15's the top 15
        /// less 2^14.
        template <typename V>
        std::vector<V> input(std::size_t count = frames) {
            std::vector<V> v(count * channels);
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

        /// FNV-1a-64, one sample word per step.
        template <typename V>
        std::uint64_t fingerprint(const std::vector<V>& v) {
            using bits      = std::conditional_t<sizeof(V) == 8u, std::uint64_t,
                                                 std::conditional_t<sizeof(V) == 4u, std::uint32_t, std::uint16_t>>;
            std::uint64_t h = 0xcbf29ce484222325u;
            for (const V x : v) {
                bits b = 0;
                std::memcpy(&b, &x, sizeof b);
                h ^= b;
                h *= 0x100000001b3u;
            }
            return h;
        }

        /// The stage of `S` at `Ratio` and `Profile`, design divisor 1, from rest over the input in
        /// one call.
        template <typename S, typename Ratio, typename Profile>
        std::vector<catenae::storage_t<S>> run() {
            using stage              = catenae::basic_rational<S, channels, Ratio, Profile>;
            using v                  = catenae::storage_t<S>;
            const std::vector<v>  in = input<v>();
            const stage           s{};
            const auto            st = std::make_unique<typename stage::state>();
            catenae::no_workspace ws{};
            s.reset(*st);
            std::vector<v>    out(stage::outputs_from_rest(frames) * channels);
            const std::size_t made =
                s.run(*st, ws, catenae::span<const v>(in.data(), in.size()), catenae::span<v>(out.data(), out.size()));
            EXPECT_EQ(made * channels, out.size());
            return out;
        }

        /// The row of `L`/`M` at a profile's index.
        inline const rational_fingerprints::row* find(std::uint32_t l, std::uint32_t m, std::size_t profile) {
            for (const rational_fingerprints::row& r : rational_fingerprints::rows) {
                if (r.up == l && r.down == m && r.profile == profile) {
                    return &r;
                }
            }
            return nullptr;
        }

        /// The largest |got - want| over the block, as a fraction of the block's peak |want|.
        template <typename G, typename W>
        double error_of_peak(const std::vector<G>& got, const W* want, std::size_t count) {
            double e    = 0.0;
            double peak = 0.0;
            for (std::size_t i = 0; i < count; ++i) {
                e    = std::max(e, std::fabs(static_cast<double>(got[i]) - static_cast<double>(want[i])));
                peak = std::max(peak, std::fabs(static_cast<double>(want[i])));
            }
            return e / peak;
        }

        /// One stage's checks: double, Q15 and Q31 are SampleRateTap's bits, Q4.27 is Q31's
        /// arithmetic on the same words, and float is within `float_bound` of the block's peak from
        /// double.
        template <typename Ratio, typename Profile>
        void check(std::size_t profile, double float_bound) {
            const rational_fingerprints::row* pin = find(Ratio::up, Ratio::down, profile);
            ASSERT_NE(pin, nullptr) << Ratio::up << "/" << Ratio::down;
            const std::vector<double> d = run<double, Ratio, Profile>();
            ASSERT_EQ(d.size(), pin->frames * channels) << Ratio::up << "/" << Ratio::down;
            EXPECT_EQ(fingerprint(d), pin->f64) << Ratio::up << "/" << Ratio::down << " in double";
            EXPECT_EQ(fingerprint(run<catenae::q15, Ratio, Profile>()), pin->q15)
                << Ratio::up << "/" << Ratio::down << " in Q15";
            EXPECT_EQ(fingerprint(run<catenae::q31, Ratio, Profile>()), pin->q31)
                << Ratio::up << "/" << Ratio::down << " in Q31";
            EXPECT_EQ(fingerprint(run<catenae::q4_27, Ratio, Profile>()), pin->q31)
                << Ratio::up << "/" << Ratio::down << " in Q4.27";
            const double e = error_of_peak(run<float, Ratio, Profile>(), d.data(), d.size());
            EXPECT_LE(e, float_bound) << Ratio::up << "/" << Ratio::down << " in float";
            std::printf("[ floor ] %" PRIu32 "/%" PRIu32 " at profile %u: float within %.3g of the peak from double\n",
                        Ratio::up, Ratio::down, static_cast<unsigned>(profile), e);
        }

        /// The float bounds of one profile's sixteen stages, in the fingerprints' order.
        struct float_bounds {
            double up2, down2, up3, down3, up4, down4, up6, down6, up8, down8;
            double r3over2, r2over3, r4over3, r3over4, r8over3, r3over8;
        };

        /// A profile's sixteen stages.
        template <typename Profile>
        void check_profile(std::size_t profile, const float_bounds& b) {
            using catenae::ratio_t;
            check<ratio_t<2, 1>, Profile>(profile, b.up2);
            check<ratio_t<1, 2>, Profile>(profile, b.down2);
            check<ratio_t<3, 1>, Profile>(profile, b.up3);
            check<ratio_t<1, 3>, Profile>(profile, b.down3);
            check<ratio_t<4, 1>, Profile>(profile, b.up4);
            check<ratio_t<1, 4>, Profile>(profile, b.down4);
            check<ratio_t<6, 1>, Profile>(profile, b.up6);
            check<ratio_t<1, 6>, Profile>(profile, b.down6);
            check<ratio_t<8, 1>, Profile>(profile, b.up8);
            check<ratio_t<1, 8>, Profile>(profile, b.down8);
            check<ratio_t<3, 2>, Profile>(profile, b.r3over2);
            check<ratio_t<2, 3>, Profile>(profile, b.r2over3);
            check<ratio_t<4, 3>, Profile>(profile, b.r4over3);
            check<ratio_t<3, 4>, Profile>(profile, b.r3over4);
            check<ratio_t<8, 3>, Profile>(profile, b.r8over3);
            check<ratio_t<3, 8>, Profile>(profile, b.r3over8);
        }

    } // namespace rational_reference
} // namespace catenae_test

#endif // CATENAE_TESTS_TEST_RATIONAL_REFERENCE_H
