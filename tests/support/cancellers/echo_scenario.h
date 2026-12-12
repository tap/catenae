/// @file echo_scenario.h
/// @brief The open-loop echo scenario: a far end through a known path to a microphone with a near
/// end, hop by hop, a canceller between them, and what that lets a test measure.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/support/echo_scenario.h at c6ce7a7 (NOTICE.md):
//
//   d(n) = F(q) x(n)              the echo: the true path times the far end
//   y(n) = v(n) + d(n)            the microphone: the near end and the echo
//   e(n) = y(n) - F_hat(q) x(n)   the canceller's residual
//
// The scenario knows d and v apart, so it reports what an observable ERLE cannot: the true
// residual echo e - v. The scenario runs in double; `canceller_dut` is catenae's canceller of one
// reference and one microphone behind it, its input rounded once to the canceller's format and
// its residual read back, so a float canceller is quantised at its boundary alone, as it is
// deployed. The dut holds its state and workspace on the heap: at 48 kHz a canceller's state is
// tens of kilobytes, past a test thread's stack on a bare-metal leg.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_ECHO_SCENARIO_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_ECHO_SCENARIO_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

#include "catenae/canceller.h"

namespace catenae_test {

    namespace cancellers {

        /// The normalised error of a path, ||f - f_hat||^2 over ||f||^2 in dB, the estimate
        /// padded with zeros or truncated to the truth's length.
        template <typename Truth, typename Estimate>
        double misalignment_db(const std::vector<Truth>& truth, const std::vector<Estimate>& estimate) {
            double num = 0.0;
            double den = 0.0;
            for (std::size_t i = 0; i < truth.size(); ++i) {
                const double t = static_cast<double>(truth[i]);
                const double e = (i < estimate.size()) ? static_cast<double>(estimate[i]) : 0.0;
                num += (t - e) * (t - e);
                den += t * t;
            }
            return 10.0 * std::log10(num / den);
        }


        /// A canceller's partitions, from its type.
        template <typename Canceller>
        struct canceller_partitions;

        template <typename S, std::size_t Refs, std::size_t Mics, std::size_t Hop, std::size_t Partitions,
                  typename Core, typename Prewhitening, typename Guard, std::size_t ShadowPartitions>
        struct canceller_partitions<
            catenae::canceller<S, Refs, Mics, Hop, Partitions, Core, Prewhitening, Guard, ShadowPartitions>>
        : std::integral_constant<std::size_t, Partitions> {};


        /// A canceller of one reference and one microphone behind hops of double: its state and
        /// workspace on the heap, reset at construction.
        template <typename Canceller>
        class canceller_dut {
          public:
            using stage                      = Canceller;
            using value_type                 = typename catenae::stage_traits<Canceller>::input_port::value_type;
            static constexpr std::size_t hop = Canceller::input_group;

            explicit canceller_dut(const Canceller& configuration)
            : m_canceller(configuration)
            , m_state(std::make_unique<typename Canceller::state>())
            , m_workspace(std::make_unique<typename Canceller::workspace>())
            , m_in(2 * hop)
            , m_out(3 * hop) {
                m_canceller.reset(*m_state);
            }

            /// A copy, its state with it, as the closed loop's probes copy a canceller.
            canceller_dut(const canceller_dut& other)
            : m_canceller(other.m_canceller)
            , m_state(std::make_unique<typename Canceller::state>(*other.m_state))
            , m_workspace(std::make_unique<typename Canceller::workspace>(*other.m_workspace))
            , m_in(other.m_in)
            , m_out(other.m_out) {}

            canceller_dut(canceller_dut&&) noexcept = default;

            canceller_dut& operator=(const canceller_dut& other) {
                if (this != &other) {
                    *this = canceller_dut(other);
                }
                return *this;
            }

            canceller_dut& operator=(canceller_dut&&) noexcept = default;

            ~canceller_dut() = default;

            /// One hop: far end x and microphone y in, the residual into e, each in double or in
            /// the loop's own format.
            template <typename T>
            void process_block(const T* x, const T* y, T* e) noexcept {
                for (std::size_t i = 0; i < hop; ++i) {
                    m_in[2 * i]     = static_cast<value_type>(x[i]);
                    m_in[2 * i + 1] = static_cast<value_type>(y[i]);
                }
                static_cast<void>(m_canceller.run(*m_state, *m_workspace, m_in, m_out));
                for (std::size_t i = 0; i < hop; ++i) {
                    e[i] = static_cast<T>(m_out[3 * i + 1]);
                }
            }

            /// The canceller's estimate of the last hop.
            double estimate(std::size_t i) const noexcept {
                return static_cast<double>(m_out[3 * i + 2]);
            }

            /// What the canceller reports.
            typename Canceller::reading_type reading() const noexcept {
                return Canceller::reading(*m_state);
            }

            /// The path the canceller holds, its Partitions Hop taps.
            std::vector<value_type> path() {
                std::vector<value_type> taps(Canceller::input_group * partitions());
                Canceller::path(*m_state, *m_workspace, 0, 0, taps);
                return taps;
            }

            Canceller& configuration() noexcept {
                return m_canceller;
            }

          private:
            static constexpr std::size_t partitions() noexcept {
                return canceller_partitions<Canceller>::value;
            }

            Canceller                                      m_canceller;
            std::unique_ptr<typename Canceller::state>     m_state;
            std::unique_ptr<typename Canceller::workspace> m_workspace;
            std::vector<value_type>                        m_in;
            std::vector<value_type>                        m_out;
        };


        /// The open-loop scenario over a path F, in hops of `hop`.
        class echo_sim {
          public:
            /// What one hop put where: sums of squares over its frames.
            struct hop_energies {
                double mic      = 0.0; ///< y^2, echo and near end
                double echo     = 0.0; ///< d^2, the true echo alone
                double error    = 0.0; ///< e^2, the canceller's residual
                double residual = 0.0; ///< (e - v)^2, the true residual echo
            };

            echo_sim(std::vector<double> path, std::size_t hop)
            : m_path(std::move(path))
            , m_hop(hop)
            , m_x(m_path.size() - 1 + hop)
            , m_d(hop)
            , m_y(hop)
            , m_e(hop) {}

            std::size_t hop_size() const noexcept {
                return m_hop;
            }

            /// One hop: x the far end, v the near end (null for single talk), `dut` the
            /// canceller (null: e is y).
            template <typename Dut>
            hop_energies step(const double* x, const double* v, Dut* dut) {
                const std::size_t b  = m_hop;
                const std::size_t lf = m_path.size();
                for (std::size_t i = 0; i < b; ++i) {
                    m_x[lf - 1 + i] = x[i];
                }
                // Each frame's sum runs over the taps in their order, the frames side by side, so
                // the sums are the direct form's to the bit and the inner loop vectorises.
                std::fill(m_d.begin(), m_d.end(), 0.0);
                for (std::size_t k = 0; k < lf; ++k) {
                    const double  f = m_path[k];
                    const double* h = &m_x[lf - 1 - k];
                    for (std::size_t i = 0; i < b; ++i) {
                        m_d[i] += f * h[i];
                    }
                }
                for (std::size_t i = 0; i < b; ++i) {
                    m_y[i] = (v != nullptr ? v[i] : 0.0) + m_d[i];
                }
                for (std::size_t i = 0; i + 1 < lf; ++i) {
                    m_x[i] = m_x[b + i];
                }
                if (dut != nullptr) {
                    dut->process_block(x, m_y.data(), m_e.data());
                }
                else {
                    m_e = m_y;
                }
                hop_energies out;
                for (std::size_t i = 0; i < b; ++i) {
                    const double r = m_e[i] - (v != nullptr ? v[i] : 0.0);
                    out.mic += m_y[i] * m_y[i];
                    out.echo += m_d[i] * m_d[i];
                    out.error += m_e[i] * m_e[i];
                    out.residual += r * r;
                }
                return out;
            }

            const std::vector<double>& error_hop() const noexcept {
                return m_e;
            }

            const std::vector<double>& echo_hop() const noexcept {
                return m_d;
            }

            const std::vector<double>& mic_hop() const noexcept {
                return m_y;
            }

            /// A new path of the same length, the far end's history kept: an abrupt path change.
            void set_path(const std::vector<double>& path) {
                m_path = path;
            }

          private:
            std::vector<double> m_path;
            std::size_t         m_hop;
            std::vector<double> m_x; ///< the far end's history and this hop
            std::vector<double> m_d;
            std::vector<double> m_y;
            std::vector<double> m_e;
        };


        /// What a run of the open-loop scenario measured over its window.
        struct aec_run {
            double erle_db        = 0.0;  ///< y^2 over e^2: what a canceller could measure itself
            double suppression_db = 0.0;  ///< d^2 over (e - v)^2: the true echo's, under double talk too
            bool   finite         = true; ///< no hop's error was infinite or NaN
        };

        /// The far end x, and the near end v where one is given, through `sim` and `dut` hop by
        /// hop, the energies summed from hop `from` on (MuTap's `run_aec`).
        template <typename Dut>
        aec_run run_aec(echo_sim& sim, const std::vector<double>& x, const std::vector<double>* v, Dut* dut,
                        std::size_t from = 0) {
            const std::size_t b        = sim.hop_size();
            double            mic      = 0.0;
            double            echo     = 0.0;
            double            error    = 0.0;
            double            residual = 0.0;
            aec_run           out;
            for (std::size_t blk = 0; blk < x.size() / b; ++blk) {
                const echo_sim::hop_energies en = sim.step(&x[blk * b], v != nullptr ? &(*v)[blk * b] : nullptr, dut);
                if (!std::isfinite(en.error) || !std::isfinite(en.residual)) {
                    out.finite = false;
                    continue;
                }
                if (blk >= from) {
                    mic += en.mic;
                    echo += en.echo;
                    error += en.error;
                    residual += en.residual;
                }
            }
            out.erle_db        = 10.0 * std::log10(mic / error);
            out.suppression_db = 10.0 * std::log10(echo / residual);
            return out;
        }

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_ECHO_SCENARIO_H
