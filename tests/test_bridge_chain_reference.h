/// @file test_bridge_chain_reference.h
/// @brief The coverage matrix's chains through bridge against SampleRateTap's
/// (CAT-BRIDGE-CHAIN-003): each row's chain at a profile from rest over the fingerprints' input,
/// and the checks every profile's battery makes (tests/test_bridge_chain_reference_*.cpp).
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_TESTS_TEST_BRIDGE_CHAIN_REFERENCE_H
#define CATENAE_TESTS_TEST_BRIDGE_CHAIN_REFERENCE_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "bridge_chain_fingerprints.h"
#include "bridge_matrix_rows.h"
#include "catenae/bridge_chain.h"
#include "test_rational_reference.h"

namespace catenae_test {
    namespace bridge_chain_reference {

        namespace fp = bridge_chain_fingerprints;
        namespace m  = bridge_matrix;
        using rational_reference::channels;

        /// The generator's chain input: the first 480 frames of the shared stream.
        constexpr std::size_t frames = 480;
        /// The rows.
        constexpr std::size_t row_count = sizeof m::rows / sizeof m::rows[0];

        /// Stage K of a row's chain at a tier as catenae's ratio.
        template <std::size_t Row, bool Tier120, std::size_t K>
        constexpr std::uint32_t stage_up = Tier120 ? m::rows[Row].tier120[K].up : m::rows[Row].tier70[K].up;
        template <std::size_t Row, bool Tier120, std::size_t K>
        constexpr std::uint32_t stage_down = Tier120 ? m::rows[Row].tier120[K].down : m::rows[Row].tier70[K].down;
        template <std::size_t Row, bool Tier120>
        constexpr std::size_t stages_of = Tier120 ? m::rows[Row].tier120_stages : m::rows[Row].tier70_stages;

        /// A row's chain at a tier and a profile in the format S.
        template <typename S, std::size_t Row, bool Tier120, typename Profile, typename Index>
        struct row_chain;
        template <typename S, std::size_t Row, bool Tier120, typename Profile, std::size_t... K>
        struct row_chain<S, Row, Tier120, Profile, std::index_sequence<K...>> {
            using type =
                catenae::bridge_chain<S, channels, Profile,
                                      catenae::ratio_t<stage_up<Row, Tier120, K>, stage_down<Row, Tier120, K>>...>;
        };
        template <typename S, std::size_t Row, bool Tier120, typename Profile>
        using row_chain_t =
            typename row_chain<S, Row, Tier120, Profile, std::make_index_sequence<stages_of<Row, Tier120>>>::type;

        /// The pin of a row at a profile.
        inline const fp::row* find(std::uint32_t src, std::uint32_t dst, std::size_t profile) {
            for (const fp::row& r : fp::rows) {
                if (r.src_hz == src && r.dst_hz == dst && r.profile == profile) {
                    return &r;
                }
            }
            return nullptr;
        }

        /// The chain from rest over the input, then zeros, in one call: at least `want` frames of the
        /// zero-padded stream.
        template <typename Chain, typename V>
        std::vector<V> padded(std::size_t want) {
            const Chain    c{};
            const auto     mem = std::make_unique<catenae::memory_of<Chain>>();
            std::vector<V> in  = rational_reference::input<V>(frames);
            c.reset(mem->state);
            in.resize(std::max(frames, c.frames_needed(mem->state, want)) * channels, V{0});
            const std::size_t n = in.size() / channels;
            std::vector<V>    out(c.outputs_for(mem->state, n) * channels);
            const std::size_t made =
                c.process(*mem, catenae::span<const V>(in.data(), in.size()), catenae::span<V>(out.data(), out.size()));
            EXPECT_GE(made, want);
            out.resize(std::min(made, want) * channels);
            return out;
        }

        /// The chain from rest over the input, then flushed to its end.
        template <typename Chain, typename V>
        std::vector<V> flushed() {
            const Chain          c{};
            const auto           mem = std::make_unique<catenae::memory_of<Chain>>();
            const std::vector<V> in  = rational_reference::input<V>(frames);
            c.reset(mem->state);
            std::vector<V>    out(c.outputs_for(mem->state, frames) * channels);
            const std::size_t made =
                c.process(*mem, catenae::span<const V>(in.data(), in.size()), catenae::span<V>(out.data(), out.size()));
            out.resize(made * channels);
            const std::size_t tail = c.flush_remaining(mem->state);
            std::vector<V>    rest(c.outputs_for(mem->state, tail) * channels + channels);
            std::size_t       got = 0;
            while (c.flush_remaining(mem->state) > 0 && got * channels < rest.size()) {
                got += c.flush(*mem, catenae::span<V>(rest.data() + got * channels, rest.size() - got * channels));
            }
            EXPECT_GT(got, 0u) << "a flush writes its tail";
            out.insert(out.end(), rest.begin(), rest.begin() + static_cast<std::ptrdiff_t>(got * channels));
            return out;
        }

        /// One row's checks at a profile: double, Q15 and Q31 SampleRateTap's process and flush bit
        /// for bit, Q4.27 Q31's words, its own flush the zero-padded stream's prefix; float's error
        /// from double, as a fraction of the block's peak, returned.
        template <std::size_t Row, bool Tier120, typename Profile>
        double check(std::size_t profile) {
            const m::row&  r   = m::rows[Row];
            const fp::row* pin = find(r.src_hz, r.dst_hz, profile);
            EXPECT_NE(pin, nullptr) << r.src_hz << " -> " << r.dst_hz;
            if (pin == nullptr) {
                return 0.0;
            }
            {
                using q15_chain                     = row_chain_t<catenae::q15, Row, Tier120, Profile>;
                const std::vector<std::int16_t> q   = padded<q15_chain, std::int16_t>(pin->frames);
                const std::vector<std::int16_t> own = flushed<q15_chain, std::int16_t>();
                const std::size_t               n   = std::min(own.size(), q.size());
                EXPECT_EQ(rational_reference::fingerprint(q), pin->q15) << r.src_hz << " -> " << r.dst_hz << " in Q15";
                EXPECT_EQ(std::memcmp(own.data(), q.data(), n * sizeof(std::int16_t)), 0)
                    << r.src_hz << " -> " << r.dst_hz << "'s flush";
            }
            EXPECT_EQ(rational_reference::fingerprint(
                          padded<row_chain_t<catenae::q31, Row, Tier120, Profile>, std::int32_t>(pin->frames)),
                      pin->q31)
                << r.src_hz << " -> " << r.dst_hz << " in Q31";
            EXPECT_EQ(rational_reference::fingerprint(
                          padded<row_chain_t<catenae::q4_27, Row, Tier120, Profile>, std::int32_t>(pin->frames)),
                      pin->q31)
                << r.src_hz << " -> " << r.dst_hz << " in Q4.27";
            const std::vector<double> d = padded<row_chain_t<double, Row, Tier120, Profile>, double>(pin->frames);
            EXPECT_EQ(rational_reference::fingerprint(d), pin->f64) << r.src_hz << " -> " << r.dst_hz << " in double";
            const std::vector<float> f = padded<row_chain_t<float, Row, Tier120, Profile>, float>(pin->frames);
            return rational_reference::error_of_peak(f, d.data(), d.size());
        }

        /// Every row at a profile, its tier's chain: float's worst error within `float_bound`.
        template <bool Tier120, typename Profile, std::size_t... Row>
        void check_rows(std::size_t profile, double float_bound, std::index_sequence<Row...>) {
            const double errors[] = {check<Row, Tier120, Profile>(profile)...};
            double       worst    = 0.0;
            for (const double e : errors) {
                worst = std::max(worst, e);
            }
            EXPECT_LE(worst, float_bound) << "in float at profile " << profile;
            std::printf("[ floor ] the 90 rows at profile %u: float within %.3g of the peak from double\n",
                        static_cast<unsigned>(profile), worst);
        }

        /// The 90 rows at a profile.
        template <bool Tier120, typename Profile>
        void check_profile(std::size_t profile, double float_bound) {
            check_rows<Tier120, Profile>(profile, float_bound, std::make_index_sequence<row_count>{});
        }

    } // namespace bridge_chain_reference
} // namespace catenae_test

#endif // CATENAE_TESTS_TEST_BRIDGE_CHAIN_REFERENCE_H
