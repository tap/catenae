/// @file test_canceller_coupled.cpp
/// @brief The coupled Kalman core: `kalman` at one reference and beside a silent reference, bit
/// for bit, its covariances held, and a stereo far end and two far ends of their own measured.
//
// Copyright 2026 Timothy Place
//
// The coupled core (docs/design/joint_update.md) holds, per partition and bin, the covariance
// between two references' filter values and updates them together. Here it is run open loop on the
// echo preset in float at 16 kHz, a hop of 128 frames, eight partitions, as
// test_canceller_references.cpp runs the diagonal form: at one reference, and over a reference
// silent since reset, it is `kalman` bit for bit; its state costs the other cores nothing.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/battery.h"
#include "cancellers/echo_scenario.h"
#include "cancellers/rooms.h"
#include "catenae/canceller.h"

namespace {

    namespace cn = catenae_test::cancellers;

    constexpr std::size_t k_hop  = 128;
    constexpr std::size_t parts  = 8;
    constexpr std::size_t taps   = k_hop * parts;
    constexpr double      k_rate = 16000.0;

    template <typename S, std::size_t Refs, typename Core>
    using stage = catenae::canceller<S, Refs, 1, k_hop, parts, Core>;


    /// The references battery's talkers: speech, a noise through two resonances; a held note, a
    /// pulse train of period 53 through a resonance at 300 Hz over a faint noise; or white noise.
    enum class talker { speech, held, white };

    class source {
      public:
        source(talker kind, unsigned seed)
        : m_kind(kind)
        , m_gen(seed) {}

        double next() {
            constexpr double pi   = 3.14159265358979323846;
            const double     a1[] = {-2.0 * 0.97 * std::cos(0.03 * 2.0 * pi * 3.0), 0.97 * 0.97};
            const double     a2[] = {-2.0 * 0.95 * std::cos(0.11 * 2.0 * pi * 3.0), 0.95 * 0.95};
            if (m_kind == talker::white) {
                return m_dist(m_gen);
            }
            if (m_kind == talker::held) {
                double w = (m_n % 53 == 0) ? 7.0 : 0.0;
                w += 0.01 * m_dist(m_gen);
                ++m_n;
                const double b[] = {-2.0 * 0.9 * std::cos(2.0 * pi * 300.0 / k_rate), 0.81};
                w                = w - b[0] * m_s1[0] - b[1] * m_s1[1];
                m_s1[1]          = m_s1[0];
                m_s1[0]          = w;
                return 0.3 * w;
            }
            double w = m_dist(m_gen);
            w        = w - a1[0] * m_s1[0] - a1[1] * m_s1[1];
            m_s1[1]  = m_s1[0];
            m_s1[0]  = w;
            w        = w - a2[0] * m_s2[0] - a2[1] * m_s2[1];
            m_s2[1]  = m_s2[0];
            m_s2[0]  = w;
            return 0.1 * w;
        }

      private:
        talker                m_kind;
        std::mt19937          m_gen;
        cn::normal<double>    m_dist{0.0, 1.0};
        std::array<double, 2> m_s1{};
        std::array<double, 2> m_s2{};
        std::size_t           m_n = 0;
    };


    /// A path's next output over a ring of its history.
    class fir {
      public:
        explicit fir(std::vector<double> h)
        : m_h(std::move(h))
        , m_x(m_h.size(), 0.0) {}

        double step(double v) {
            m_at       = (m_at + m_x.size() - 1) % m_x.size();
            m_x[m_at]  = v;
            double acc = 0.0;
            for (std::size_t k = 0; k < m_h.size(); ++k) {
                acc += m_h[k] * m_x[(m_at + k) % m_x.size()];
            }
            return acc;
        }

      private:
        std::vector<double> m_h;
        std::vector<double> m_x;
        std::size_t         m_at = 0;
    };


    /// A canceller with its state and workspace on the heap, run a hop at a time.
    template <typename S, std::size_t Refs, typename Core>
    struct dut {
        using stage_type = stage<S, Refs, Core>;
        stage_type                                      c;
        std::unique_ptr<typename stage_type::state>     st  = std::make_unique<typename stage_type::state>();
        std::unique_ptr<typename stage_type::workspace> ws  = std::make_unique<typename stage_type::workspace>();
        std::vector<S>                                  in  = std::vector<S>((Refs + 1) * k_hop);
        std::vector<S>                                  out = std::vector<S>((Refs + 2) * k_hop);

        explicit dut(const stage_type& s)
        : c(s) {
            c.reset(*st);
        }

        /// One hop of the references x[r] and the microphone y; out holds the references, the
        /// residual and the estimate.
        void run(const std::array<const double*, Refs>& x, const double* y) {
            for (std::size_t i = 0; i < k_hop; ++i) {
                for (std::size_t r = 0; r < Refs; ++r) {
                    in[i * (Refs + 1) + r] = static_cast<S>(x[r][i]);
                }
                in[i * (Refs + 1) + Refs] = static_cast<S>(y[i]);
            }
            c.run(*st, *ws, catenae::span<const S>(in.data(), in.size()), catenae::span<S>(out.data(), out.size()));
        }

        S residual(std::size_t i) const {
            return out[i * (Refs + 2) + Refs];
        }

        S estimate(std::size_t i) const {
            return out[i * (Refs + 2) + Refs + 1];
        }
    };


    /// The echo preset at 16 kHz, its novelty discount and narrowband guard on or off.
    template <typename S, std::size_t Refs, typename Core>
    stage<S, Refs, Core> echo(bool novelty, bool guard) {
        auto spec = stage<S, Refs, Core>::spec_type::echo(static_cast<S>(k_rate));
        if (!novelty) {
            spec = spec.with_novelty_smoothing(S(0));
        }
        if (!guard) {
            spec = spec.with_narrowband_guard(S(0));
        }
        const auto made = stage<S, Refs, Core>::from_spec(spec);
        EXPECT_TRUE(made.has_value());
        return made.value();
    }


    /// Four seconds of a held note and then speech through a path: whether the coupled core over
    /// the live reference, a second silent beside it first or second, gave `kalman` alone's
    /// residual and estimate, bit for bit.
    template <typename S>
    bool silent_reference_is_kalman(bool novelty, bool guard) {
        const std::vector<double>          f = cn::random_decaying_rir<double>(taps - 64, 31);
        fir                                path(f);
        source                             held(talker::held, 7);
        source                             speech(talker::speech, 8);
        std::mt19937                       noise_gen(9);
        cn::normal<double>                 noise(0.0, 1.0);
        dut<S, 1, catenae::kalman>         alone(echo<S, 1, catenae::kalman>(novelty, guard));
        dut<S, 1, catenae::coupled_kalman> one(echo<S, 1, catenae::coupled_kalman>(novelty, guard));
        dut<S, 2, catenae::coupled_kalman> second_silent(echo<S, 2, catenae::coupled_kalman>(novelty, guard));
        dut<S, 2, catenae::coupled_kalman> first_silent(echo<S, 2, catenae::coupled_kalman>(novelty, guard));
        std::array<double, k_hop>          x{};
        std::array<double, k_hop>          y{};
        const std::array<double, k_hop>    zero{};
        const auto                         hops = static_cast<std::size_t>(4.0 * k_rate / static_cast<double>(k_hop));
        bool                               same = true;
        for (std::size_t blk = 0; blk < hops; ++blk) {
            source& talking = blk < hops / 2 ? held : speech;
            for (std::size_t i = 0; i < k_hop; ++i) {
                x[i] = talking.next();
                y[i] = path.step(x[i]) + 1e-4 * noise(noise_gen);
            }
            alone.run({x.data()}, y.data());
            one.run({x.data()}, y.data());
            second_silent.run({x.data(), zero.data()}, y.data());
            first_silent.run({zero.data(), x.data()}, y.data());
            for (std::size_t i = 0; i < k_hop; ++i) {
                same = same && cn::same_bits(alone.residual(i), one.residual(i))
                       && cn::same_bits(alone.estimate(i), one.estimate(i))
                       && cn::same_bits(alone.residual(i), second_silent.residual(i))
                       && cn::same_bits(alone.estimate(i), second_silent.estimate(i))
                       && cn::same_bits(alone.residual(i), first_silent.residual(i))
                       && cn::same_bits(alone.estimate(i), first_silent.estimate(i));
            }
        }
        return same;
    }


    TEST(canceller_coupled, OneReferenceAndASilentReferenceAreKalman) {
        for (const bool novelty : {true, false}) {
            for (const bool guard : {true, false}) {
                EXPECT_TRUE(silent_reference_is_kalman<float>(novelty, guard)) << novelty << guard;
                EXPECT_TRUE(silent_reference_is_kalman<double>(novelty, guard)) << novelty << guard;
            }
        }
    }

} // namespace
