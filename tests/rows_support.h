/// @file rows_support.h
/// @brief What the rows' battery shares: a design's numbers compared by their bits, a dense search of
/// a design's delay by the public reading, and words of any bits.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TESTS_ROWS_SUPPORT_H
#define CATENAE_TESTS_ROWS_SUPPORT_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/latency_band.h"
#include "catenae/response.h"
#include "catenae/stage_traits.h"

namespace rows_support {

    inline constexpr double k_pi = 3.141592653589793238462643383279502884;

    /// How many draws a test makes: a tenth as many on an emulated core.
    constexpr int draws(int hosted) noexcept {
#if defined(CATENAE_TEST_EMULATED)
        return hosted / 10;
#else
        return hosted;
#endif
    }

    /// A number's bits.
    inline std::uint32_t bits_of(float x) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &x, sizeof bits);
        return bits;
    }

    /// Every number two designs state, compared by its bits.
    template <typename Design, typename Other>
    void expect_same_numbers(const Design& a, const Other& b) {
        EXPECT_EQ(bits_of(a.latency().nominal), bits_of(b.latency().nominal));
        EXPECT_EQ(bits_of(a.latency().deviation), bits_of(b.latency().deviation))
            << static_cast<double>(a.latency().deviation) << " and " << static_cast<double>(b.latency().deviation);
        EXPECT_EQ(a.tail_frames(), b.tail_frames());
        EXPECT_EQ(a.practical_tail_frames(), b.practical_tail_frames());
        EXPECT_EQ(bits_of(a.flush_residue()), bits_of(b.flush_residue()));
    }

    /// A stage of one channel, run alone from a reset state over a span at a time.
    template <typename Stage>
    class runner {
      public:
        explicit runner(const Stage& stage)
        : m_chain(stage) {
            m_chain.reset(m_state);
        }

        template <typename In, typename Out>
        void run(const In& in, Out& out) {
            static_cast<void>(m_chain.process(m_state, m_workspace, in, out));
        }

      private:
        using chain_type = decltype(catenae::chain(std::declval<Stage>()));

        chain_type                     m_chain;
        typename chain_type::state     m_state{};
        typename chain_type::workspace m_workspace{};
    };

    /// Words drawn from every pattern of bits, NaNs and infinities among them, and from the ordinary
    /// ones, by a xorshift that is the same on every target.
    class words {
      public:
        explicit words(std::uint64_t seed)
        : m_state(seed) {}

        std::uint64_t next() {
            m_state ^= m_state << 13U;
            m_state ^= m_state >> 7U;
            m_state ^= m_state << 17U;
            return m_state;
        }

        /// From 0 to 1.
        double unit() {
            return static_cast<double>(next() >> 11U) * 1.1102230246251565e-16;
        }

        double between(double low, double high) {
            return low + (high - low) * unit();
        }

        /// A double of any bits.
        double any() {
            const std::uint64_t bits = next();
            double              x    = 0.0;
            std::memcpy(&x, &bits, sizeof x);
            return x;
        }

        /// A float of any bits.
        float any_float() {
            const auto bits = static_cast<std::uint32_t>(next() >> 32U);
            float      x    = 0.0f;
            std::memcpy(&x, &bits, sizeof x);
            return x;
        }

      private:
        std::uint64_t m_state;
    };

    /// The largest departure of a design's delay from `nominal` over the frequencies whose power gain is
    /// at least `fraction` of the largest, read by the public reading at the tangents given, at DC and at
    /// Nyquist.
    template <typename Design>
    double dense_deviation(const Design& design, double nominal, double fraction, const std::vector<double>& tangents) {
        std::vector<double> at{0.0, 0.5};
        for (const double x : tangents) {
            at.push_back(std::atan(x) / k_pi);
        }
        std::vector<double> power;
        double              most = 0.0;
        for (const double f : at) {
            const auto h = catenae::response_at(design, f);
            power.push_back(h.re * h.re + h.im * h.im);
            most = std::fmax(most, power.back());
        }
        double worst = 0.0;
        for (std::size_t i = 0; i < at.size(); ++i) {
            if (power[i] >= fraction * most) {
                worst = std::fmax(worst, std::fabs(catenae::group_delay_at(design, at[i]) - nominal));
            }
        }
        return worst;
    }

    /// Tangents from 1e-4 to 1e4, `per_octave` to the octave.
    inline std::vector<double> octave_tangents(int per_octave) {
        std::vector<double> xs;
        for (double x = 1e-4; x < 1e4; x *= std::exp2(1.0 / per_octave)) {
            xs.push_back(x);
        }
        return xs;
    }

} // namespace rows_support

#endif // CATENAE_TESTS_ROWS_SUPPORT_H
