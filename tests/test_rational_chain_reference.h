/// @file test_rational_chain_reference.h
/// @brief rational's named chains against SampleRateTap's (CAT-RATIONAL-CHAIN-003): each chain run
/// over the fingerprints' input and zero-padded to their length, its flush against that padding,
/// and the checks every profile's battery makes (tests/test_rational_chain_reference_*.cpp).
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_TESTS_TEST_RATIONAL_CHAIN_REFERENCE_H
#define CATENAE_TESTS_TEST_RATIONAL_CHAIN_REFERENCE_H

#include <algorithm>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/rational_chain.h"
#include "rational_chain_fingerprints.h"
#include "test_rational_reference.h"

namespace catenae_test {
    namespace rational_chain_reference {

        namespace fp = rational_chain_fingerprints;
        using rational_reference::channels;

        /// The generator's chain input: the first 480 frames of the shared stream.
        constexpr std::size_t frames = 480;

        /// The pin of a chain at a profile.
        inline const fp::row* find(const char* name, std::size_t profile) {
            for (const fp::row& r : fp::rows) {
                if (r.profile == profile && std::strcmp(r.name, name) == 0) {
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
            const auto     m  = std::make_unique<catenae::memory_of<Chain>>();
            std::vector<V> in = rational_reference::input<V>(frames);
            c.reset(m->state);
            in.resize(std::max(frames, c.frames_needed(m->state, want)) * channels, V{0});
            const std::size_t n = in.size() / channels;
            std::vector<V>    out(c.outputs_for(m->state, n) * channels);
            const std::size_t made =
                c.process(*m, catenae::span<const V>(in.data(), in.size()), catenae::span<V>(out.data(), out.size()));
            EXPECT_GE(made, want);
            out.resize(std::min(made, want) * channels);
            return out;
        }

        /// The chain from rest over the input, then flushed to its end, one call each.
        template <typename Chain, typename V>
        std::vector<V> flushed() {
            const Chain          c{};
            const auto           m  = std::make_unique<catenae::memory_of<Chain>>();
            const std::vector<V> in = rational_reference::input<V>(frames);
            c.reset(m->state);
            std::vector<V>    out(c.outputs_for(m->state, frames) * channels);
            const std::size_t made =
                c.process(*m, catenae::span<const V>(in.data(), in.size()), catenae::span<V>(out.data(), out.size()));
            out.resize(made * channels);
            const std::size_t tail = c.flush_remaining(m->state);
            std::vector<V>    rest(c.outputs_for(m->state, tail) * channels + channels);
            std::size_t       got = 0;
            while (c.flush_remaining(m->state) > 0 && got * channels < rest.size()) {
                got += c.flush(*m, catenae::span<V>(rest.data() + got * channels, rest.size() - got * channels));
            }
            EXPECT_GT(got, 0u) << "a flush writes its tail";
            out.insert(out.end(), rest.begin(), rest.begin() + static_cast<std::ptrdiff_t>(got * channels));
            return out;
        }

        /// One chain's checks at a profile: double, Q15 and Q31 are SampleRateTap's process and flush
        /// bit for bit, Q4.27 Q31's words, float within `float_bound` of the block's peak from double,
        /// and its own flush the zero-padded stream's prefix.
        template <template <typename, std::size_t, typename> class F, typename Profile>
        void check(const char* name, std::size_t profile, double float_bound) {
            const fp::row* pin = find(name, profile);
            ASSERT_NE(pin, nullptr) << name;
            using q15_chain = F<catenae::q15, channels, Profile>;
            {
                // Q15 first, the smallest, and its own flush the padded stream's prefix (F16): the same
                // frames as far as both go. Freed before the other formats run.
                const std::vector<std::int16_t> q   = padded<q15_chain, std::int16_t>(pin->frames);
                const std::vector<std::int16_t> own = flushed<q15_chain, std::int16_t>();
                const std::size_t               n   = std::min(own.size(), q.size());
                EXPECT_EQ(rational_reference::fingerprint(q), pin->q15) << name << " in Q15";
                EXPECT_EQ(std::memcmp(own.data(), q.data(), n * sizeof(std::int16_t)), 0) << name << "'s flush";
            }
            const std::uint64_t q31 =
                rational_reference::fingerprint(padded<F<catenae::q31, channels, Profile>, std::int32_t>(pin->frames));
            const std::uint64_t q4_27 = rational_reference::fingerprint(
                padded<F<catenae::q4_27, channels, Profile>, std::int32_t>(pin->frames));
            EXPECT_EQ(q31, pin->q31) << name << " in Q31";
            EXPECT_EQ(q4_27, pin->q31) << name << " in Q4.27";
            const std::vector<double> d = padded<F<double, channels, Profile>, double>(pin->frames);
            EXPECT_EQ(rational_reference::fingerprint(d), pin->f64) << name << " in double";
            const std::vector<float> f = padded<F<float, channels, Profile>, float>(pin->frames);
            const double             e = rational_reference::error_of_peak(f, d.data(), d.size());
            EXPECT_LE(e, float_bound) << name << " in float";
            std::printf("[ floor ] %s at profile %u: float within %.3g of the peak from double\n", name,
                        static_cast<unsigned>(profile), e);
        }

    } // namespace rational_chain_reference
} // namespace catenae_test

#endif // CATENAE_TESTS_TEST_RATIONAL_CHAIN_REFERENCE_H
