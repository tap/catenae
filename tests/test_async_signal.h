/// @file test_async_signal.h
/// @brief Two clocks on one thread carrying a signal through the asynchronous converter, for the
/// batteries that measure its own output: the producer pushes buffers of a signal at the input
/// clock, which may drift, and each pull is handed to the test as it is made.
//
// Copyright 2026 Timothy Place
//
// The pacing is that of tests/test_async_sim.h and of SampleRateTap's two_clock_sim
// (async/tests/support/two_clock_sim.h at 4496888): whichever clock is due next runs, so a run is
// reproducible. A link keeps the clocks' times between runs, so a test can stall the consumer or
// restart the converter between two of them.

#ifndef CATENAE_TESTS_TEST_ASYNC_SIGNAL_H
#define CATENAE_TESTS_TEST_ASYNC_SIGNAL_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/async.h"
#include "catenae/narrow.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae_test/analysis.h"

namespace catenae_test {

    namespace async_signal {

        namespace an = catenae_test::analysis;

        constexpr double pi = an::pi;

        /// One, in the units of S's storage: 1 in a floating format, 2^F in a fixed one of F
        /// fraction bits (2^15, 2^31, and 2^27 in Q4.27).
        template <typename S>
        double unity() noexcept {
            if constexpr (catenae::format_traits<S>::is_fixed_point) {
                return std::ldexp(1.0, catenae::format_traits<S>::fraction_bits);
            }
            else {
                return 1.0;
            }
        }

        /// `x`, in units of S's one, as S's storage: rounded and saturated in a fixed format.
        template <typename S>
        catenae::storage_t<S> to_storage(double x) noexcept {
            if constexpr (catenae::format_traits<S>::is_fixed_point) {
                return catenae::round_sat<catenae::storage_t<S>>(x * unity<S>());
            }
            else {
                return static_cast<catenae::storage_t<S>>(x);
            }
        }

        /// A stored value in units of S's one, exactly.
        template <typename S>
        double from_storage(catenae::storage_t<S> v) noexcept {
            return static_cast<double>(v) / unity<S>();
        }

        /// Whether a report is of a locked converter: tracking or quiet.
        inline bool locked(const catenae::async_report& r) noexcept {
            return r.phase == catenae::async_phase::track || r.phase == catenae::async_phase::quiet;
        }

        /// The two clocks of a link, and the buffers each side moves.
        struct pacing {
            double      in_rate;  ///< the producer's clock, in Hz
            double      out_rate; ///< the consumer's
            std::size_t push;     ///< frames a push
            std::size_t pull;     ///< frames a pull
        };

        /// The producer's clock at its nominal rate throughout.
        inline double steady(double) noexcept {
            return 1.0;
        }

        /// One converter between two clocks: its state at rest, and the clocks' times.
        template <typename J>
        class link {
          public:
            using format = typename J::sink_port::format;     ///< the converter's sample format
            using value  = typename J::sink_port::value_type; ///< its storage

            static constexpr std::size_t channels = J::sink_port::channels; ///< its channels

            link(const J& j, const pacing& clocks)
            : m_j(j)
            , m_clocks(clocks)
            , m_state(std::make_unique<typename J::state>())
            , m_in(clocks.push * channels)
            , m_out(clocks.pull * channels) {}

            /// Runs for `seconds` more of the consumer's clock. `signal(i, c)` is input frame i of
            /// channel c, in units of the format's one; `drift(t)` scales the producer's rate at
            /// its time t; `seen(out, frames, made, t)` takes each pull: its interleaved buffer,
            /// the frames the converter made of it, and the consumer's time at its start.
            template <typename Signal, typename Drift, typename Seen>
            void run(double seconds, Signal&& signal, Drift&& drift, Seen&& seen) {
                const double until = m_t_out + seconds;
                while (m_t_out < until) {
                    if (m_t_in <= m_t_out) {
                        for (std::size_t f = 0; f < m_clocks.push; ++f, ++m_pushed) {
                            for (std::size_t c = 0; c < channels; ++c) {
                                m_in[f * channels + c] = to_storage<format>(signal(m_pushed, c));
                            }
                        }
                        static_cast<void>(m_j.push(*m_state, catenae::span<const value>(m_in.data(), m_in.size())));
                        m_t_in += static_cast<double>(m_clocks.push) / (m_clocks.in_rate * drift(m_t_in));
                        continue;
                    }
                    const std::size_t made = m_j.pull(*m_state, catenae::span<value>(m_out.data(), m_out.size()));
                    seen(static_cast<const value*>(m_out.data()), m_clocks.pull, made, m_t_out);
                    m_t_out += static_cast<double>(m_clocks.pull) / m_clocks.out_rate;
                }
            }

            /// The same at a steady producer's clock.
            template <typename Signal, typename Seen>
            void run(double seconds, Signal&& signal, Seen&& seen) {
                run(seconds, signal, steady, seen);
            }

            /// The converter's report now.
            catenae::async_report report() const noexcept {
                return m_j.report(*m_state);
            }

            /// The converter's state, for what a test does to it between runs.
            typename J::state& state() noexcept {
                return *m_state;
            }

            /// Input frames the producer has offered.
            std::uint64_t pushed() const noexcept {
                return m_pushed;
            }

          private:
            const J&                           m_j;
            pacing                             m_clocks;
            std::unique_ptr<typename J::state> m_state; // value-initialised: at rest
            std::vector<value>                 m_in;
            std::vector<value>                 m_out;
            double                             m_t_in   = 0.0;
            double                             m_t_out  = 0.0;
            std::uint64_t                      m_pushed = 0;
        };

        /// A pull nobody looks at.
        template <typename V>
        void unseen(const V*, std::size_t, std::size_t, double) noexcept {}

        /// What a tone through a converter measures.
        struct tone_result {
            double                snr_db;    ///< the fitted sine's power over its residual's
            double                amplitude; ///< the fitted amplitude, in units of the format's one
            double                ratio;     ///< the fitted frequency over the one the clocks imply
            catenae::async_report end;       ///< the report at the end
        };

        /// SampleRateTap's quality scenario (async/tests/test_quality.cpp at 4496888) at any tone:
        /// a sine of `hz` at `level` of the format's one pushed a frame at a time at `rate`
        /// (1 + ppm 1e-6) and pulled a frame at a time at `rate` for `seconds`; the last second
        /// fitted by a sine whose frequency is tracked.
        template <typename J>
        tone_result tone(const J& j, double rate, double hz, double ppm, double level, double seconds) {
            const double        ratio = 1.0 + ppm * 1e-6;
            link<J>             l(j, pacing{rate * ratio, rate, 1, 1});
            const double        nu = hz / rate;
            std::vector<double> tail;
            tail.reserve(static_cast<std::size_t>(rate) + 16);
            l.run(
                seconds,
                [nu, level](std::uint64_t i, std::size_t) {
                    return level * std::sin(2.0 * pi * nu * static_cast<double>(i));
                },
                [&](const typename link<J>::value* out, std::size_t frames, std::size_t, double t) {
                    if (t >= seconds - 1.0) {
                        for (std::size_t n = 0; n < frames; ++n) {
                            tail.push_back(from_storage<typename link<J>::format>(out[n]));
                        }
                    }
                });
            const an::sine_fit fit = an::fit_sine_tracked(tail, nu * ratio);
            return {an::snr_db(fit), fit.amplitude, fit.freq_norm / (nu * ratio), l.report()};
        }

    } // namespace async_signal

} // namespace catenae_test

#endif // CATENAE_TESTS_TEST_ASYNC_SIGNAL_H
