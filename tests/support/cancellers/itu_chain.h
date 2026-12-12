/// @file itu_chain.h
/// @brief The G.168 rows' geometry, rooms, far end and meter: what a canceller's rows run on, at
/// 48 and 16 kHz.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/support/itu_chain.h and tests/test_g168.cpp at c6ce7a7 (NOTICE.md),
// the parts the bare canceller's rows use; the suppressor's chain joins them with the suppressor.
// G.168 disclaims acoustic scope, so its tests' structure and pass criteria are transplanted onto
// acoustic paths and reported as "G.168-adapted", never as compliance: the primary path is the
// cabin scaled to an ERL of 6 dB, levels are LRin,act (the whole CSS's level 1.49 dB below it), and
// the meter is G.168's 35 ms one, unweighted, in dBm0. The two required rates run hops of 256
// with 2048 taps at 48 kHz and 1024 at 16 kHz, 43 and 64 ms of path; the 16 kHz rooms are the
// 48 kHz ones through P.501's converter, unit energy again.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_ITU_CHAIN_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_ITU_CHAIN_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <type_traits>
#include <vector>

#include "cancellers/battery.h"
#include "cancellers/echo_scenario.h"
#include "cancellers/itu_levels.h"
#include "cancellers/itu_signals.h"
#include "catenae/canceller.h"
#include "catenae/residual_suppressor.h"
#include "rooms/rir_cabin.h"
#include "rooms/rir_studio.h"

// The ITU rows run on the hosted legs, as MuTap's did: every one is seconds of signal at 48 or
// 16 kHz through a path of a thousand or two taps. Built with CATENAE_TEST_CLAIMS, in
// `catenae_tests_echo_claims`, each row runs at both rates; built without it, in
// `catenae_tests_suppressor`, a row runs at the rates `required_rates()` gives, its canary.
#if defined(CATENAE_TEST_CLAIMS)
#define CATENAE_TEST_ITU_CLAIMS 1
#else
#define CATENAE_TEST_ITU_CLAIMS 0
#endif

#if CATENAE_TEST_ITU_CLAIMS || !defined(CATENAE_TEST_EMULATED)
#define CATENAE_TEST_ITU_ROWS 1
#else
#define CATENAE_TEST_ITU_ROWS 0
#endif

namespace catenae_test {

    namespace cancellers {

        namespace itu {

            /// One required rate and the geometry the rows run at it.
            struct rate_setup {
                double      fs;
                std::size_t hop;
                std::size_t taps;
                bool        native; ///< whether the rooms are at this rate as written
            };

            inline constexpr rate_setup setup_48k{48000.0, 256, 2048, true};
            inline constexpr rate_setup setup_16k{16000.0, 256, 1024, false};

            /// The rates a row runs at: both as a claim, its canary's otherwise.
            inline std::vector<rate_setup> required_rates() {
#if CATENAE_TEST_ITU_CLAIMS
                return {setup_48k, setup_16k};
#else
                return {setup_16k};
#endif
            }


            /// The rows' rooms.
            enum class room { cabin, studio };


            /// A room at a required rate, unit energy, its first `taps` taps.
            inline std::vector<double> compliance_path(room r, const rate_setup& rs) {
                const float*        rir = (r == room::cabin) ? rooms::cabin : rooms::studio;
                std::vector<double> p(rir, rir + 4096);
                if (!rs.native) {
                    p = resample(p, 48000.0, rs.fs, 0);
                }
                p.resize(rs.taps);
                double e = 0.0;
                for (const double v : p) {
                    e += v * v;
                }
                for (double& v : p) {
                    v /= std::sqrt(e);
                }
                return p;
            }


            /// A room scaled to an echo return loss of `erl_db`.
            inline std::vector<double> erl_path(room r, const rate_setup& rs, double erl_db) {
                std::vector<double> p = compliance_path(r, rs);
                for (double& v : p) {
                    v *= std::pow(10.0, -erl_db / 20.0);
                }
                return p;
            }


            /// The shaped CSS of `periods` periods at LRin,act `l_act`.
            inline std::vector<double> css_at_act(double l_act, std::size_t periods, const rate_setup& rs) {
                css_config cc;
                cc.periods            = periods;
                cc.shaped             = true;
                std::vector<double> x = make_css_at(cc, rs.fs);
                set_level_dbm0(x, l_act - 1.49);
                return x;
            }


            /// G.168's meter: the 35 ms trace in dBm0.
            inline std::vector<double> g168_meter(const std::vector<double>& out, double fs) {
                return exp_level_meter(fs, 0.035).trace_dbm0(out);
            }


            /// A trace's largest value over [t0, t1) seconds.
            inline double max_in(const std::vector<double>& trace, double fs, double t0, double t1) {
                double v = -1e9;
                for (auto i = static_cast<std::size_t>(t0 * fs);
                     i < std::min(trace.size(), static_cast<std::size_t>(t1 * fs)); ++i) {
                    v = std::max(v, trace[i]);
                }
                return v;
            }


            /// Figure 11's bound on the residual with no NLP, dBm0, at LRin,act `l_act`.
            inline double fig11(double l_act) {
                return -55.0 + (l_act + 30.0) * 25.0 / 30.0;
            }


            /// A processor over the far end x on the scenario `sim`: the residual, hop by hop.
            template <typename Dut>
            std::vector<double> run_on(echo_sim& sim, Dut& dut, const std::vector<double>& x) {
                const std::size_t   b = sim.hop_size();
                std::vector<double> out;
                out.reserve(x.size());
                for (std::size_t blk = 0; blk + 1 <= x.size() / b; ++blk) {
                    static_cast<void>(sim.step(&x[blk * b], nullptr, &dut));
                    out.insert(out.end(), sim.error_hop().begin(), sim.error_hop().end());
                }
                return out;
            }


            // ------------------------------------------------------------------------ the chain

            /// The suppressor's chain's numbers, each stage's at the chain's hop.
            template <typename S, typename Core = catenae::kalman>
            struct chain_numbers {
                catenae::canceller_numbers<S, Core>     canceller;
                catenae::residual_suppressor_numbers<S> suppressor;
            };


            /// The chain at its two echo presets and hop `Hop`: what the designers make of the
            /// canceller's `echo(rate)` and the suppressor's `echo(rate, Hop)`.
            template <typename S, std::size_t Hop>
            chain_numbers<S> echo_numbers_at(double fs) {
                const auto c = catenae::canceller_design<S, 1, 1, Hop>::from_spec(
                    catenae::canceller_spec<S, 1, 1>::echo(static_cast<S>(fs)));
                const auto s = catenae::residual_suppressor_design<S, Hop>::from_spec(
                    catenae::residual_suppressor_spec<S>::echo(static_cast<S>(fs), Hop));
                EXPECT_TRUE(c.has_value() && s.has_value()) << fs;
                chain_numbers<S> n{c->numbers(), s->numbers()};
#if defined(CATENAE_TEST_ITU_MUTAP_COUNTS) || defined(CATENAE_TEST_ITU_MUTAP_NUMBERS)
                // In float at 16 kHz and a hop of 256 the designers' ratio of the hops is 3.0000002,
                // and four numbers are not MuTap's preset's: these set them as MuTap's, the two
                // counts alone or with the two factors (the cancellers' design, 12.7 and its V).
                if (std::is_same<S, float>::value && Hop == 256 && fs < 20000.0) {
                    n.canceller.rescue_hold     = 8;
                    n.canceller.rescue_cooldown = 125;
#if defined(CATENAE_TEST_ITU_MUTAP_NUMBERS)
                    n.canceller.noise_smoothing = static_cast<S>(0x1.753f7cp-1);
                    n.suppressor.gain_release   = static_cast<S>(0x1.3a6e9ap-1);
#endif
                }
#endif
                return n;
            }


            /// The chain the rows measure at a rate: its two echo presets at the rate's hop
            /// (MuTap's `chain_config`, its `aec_chain_preset`).
            template <typename S>
            chain_numbers<S> chain_config(const rate_setup& rs) {
                return rs.hop == 128 ? echo_numbers_at<S, 128>(rs.fs) : echo_numbers_at<S, 256>(rs.fs);
            }


            /// MuTap's chain at its defaults, with the transition and the prior of its echo preset,
            /// unscaled at any hop (MuTap's `aec_config` of test_postfilter.cpp): the suppressor's
            /// defaults, no low band, and the receive guard's 14 dB.
            template <typename S, typename Core = catenae::kalman>
            chain_numbers<S, Core> mutap_chain_defaults() {
                chain_numbers<S, Core> n{};
                if constexpr (std::is_same<Core, catenae::nlms>::value) {
                    n.canceller = nlms_defaults<S>();
                }
                else {
                    n.canceller = kalman_echo_256<S>();
                }
                n.suppressor               = suppressor_echo_256<S>(true);
                n.suppressor.low_band_bins = 0;
                return n;
            }


            /// The geometries the rows run: a hop and its partitions.
            struct geometry {
                std::size_t hop;
                std::size_t partitions;
            };


            /// A chain behind hops of double, whatever its geometry: the canceller of a core and
            /// the suppressor, or the canceller alone.
            template <typename S, typename Core>
            class any_chain {
              public:
                any_chain()                            = default;
                any_chain(const any_chain&)            = delete;
                any_chain& operator=(const any_chain&) = delete;
                virtual ~any_chain()                   = default;

                virtual void process_block(const double* x, const double* y, double* e) noexcept       = 0;
                virtual void reset() noexcept                                                          = 0;
                virtual catenae::canceller_reading<S, 1>           canceller_reading() const noexcept  = 0;
                virtual catenae::residual_suppressor_reading<S, 1> suppressor_reading() const noexcept = 0;
            };


            /// The chain of geometry (Hop, Partitions), or its canceller alone.
            template <typename S, typename Core, std::size_t Hop, std::size_t Partitions, bool Suppressed>
            class chain_of final : public any_chain<S, Core> {
                using canceller_t  = catenae::canceller<S, 1, 1, Hop, Partitions, Core>;
                using suppressor_t = catenae::residual_suppressor<S, 1, 1, Hop, 8>;
                static canceller_t make_canceller(const chain_numbers<S, Core>& n) {
                    return canceller_t{canceller_t::design_type::from_table(n.canceller)};
                }
                static suppressor_t make_suppressor(const chain_numbers<S, Core>& n) {
                    return suppressor_t{suppressor_t::design_type::from_table(n.suppressor)};
                }
                static auto make(const chain_numbers<S, Core>& n) {
                    if constexpr (Suppressed) {
                        return make_canceller(n) | make_suppressor(n);
                    }
                    else {
                        return make_canceller(n);
                    }
                }
                using stage_t = decltype(make(std::declval<const chain_numbers<S, Core>&>()));

              public:
                explicit chain_of(const chain_numbers<S, Core>& n)
                : m_stage(make(n))
                , m_memory(m_stage)
                , m_in(2 * Hop)
                , m_out(Suppressed ? Hop : 3 * Hop) {}

                void process_block(const double* x, const double* y, double* e) noexcept override {
                    for (std::size_t i = 0; i < Hop; ++i) {
                        m_in[2 * i]     = static_cast<S>(x[i]);
                        m_in[2 * i + 1] = static_cast<S>(y[i]);
                    }
                    static_cast<void>(m_stage.run(*m_memory.state, *m_memory.workspace, m_in, m_out));
                    const std::size_t width = Suppressed ? 1 : 3;
                    const std::size_t at    = Suppressed ? 0 : 1;
                    for (std::size_t i = 0; i < Hop; ++i) {
                        e[i] = static_cast<double>(m_out[width * i + at]);
                    }
                }

                void reset() noexcept override {
                    m_stage.reset(*m_memory.state);
                }

                catenae::canceller_reading<S, 1> canceller_reading() const noexcept override {
                    if constexpr (Suppressed) {
                        return canceller_t::reading(stage_t::template stage_state<canceller_t>(*m_memory.state));
                    }
                    else {
                        return canceller_t::reading(*m_memory.state);
                    }
                }

                catenae::residual_suppressor_reading<S, 1> suppressor_reading() const noexcept override {
                    if constexpr (Suppressed) {
                        return suppressor_t::reading(stage_t::template stage_state<suppressor_t>(*m_memory.state));
                    }
                    else {
                        return {};
                    }
                }

              private:
                stage_t         m_stage;
                memory<stage_t> m_memory;
                std::vector<S>  m_in;
                std::vector<S>  m_out;
            };


            /// The chain of a geometry the rows run, or its canceller alone.
            template <typename S, typename Core, bool Suppressed>
            std::unique_ptr<any_chain<S, Core>> make_chain(const chain_numbers<S, Core>& n, const geometry& g) {
                if (g.hop == 128) {
                    return std::make_unique<chain_of<S, Core, 128, 8, Suppressed>>(n);
                }
                if (g.partitions == 4) {
                    return std::make_unique<chain_of<S, Core, 256, 4, Suppressed>>(n);
                }
                return std::make_unique<chain_of<S, Core, 256, 8, Suppressed>>(n);
            }


            /// The canceller into the suppressor behind hops of double (MuTap's `compliance_dut`): the
            /// far end and the microphone rounded once to S, the send read back.
            template <typename S, typename Core = catenae::kalman>
            class compliance_dut {
              public:
                compliance_dut(const chain_numbers<S, Core>& n, const rate_setup& rs)
                : m_chain(make_chain<S, Core, true>(n, {rs.hop, rs.taps / rs.hop})) {}

                void process_block(const double* x, const double* y, double* e) noexcept {
                    m_chain->process_block(x, y, e);
                }

                void reset() noexcept {
                    m_chain->reset();
                }

                catenae::canceller_reading<S, 1> canceller_reading() const noexcept {
                    return m_chain->canceller_reading();
                }

                catenae::residual_suppressor_reading<S, 1> suppressor_reading() const noexcept {
                    return m_chain->suppressor_reading();
                }

              private:
                std::unique_ptr<any_chain<S, Core>> m_chain;
            };


            /// The canceller alone behind hops of double (MuTap's `raw_canceller_dut`): the residual.
            template <typename S, typename Core = catenae::kalman>
            class raw_canceller_dut {
              public:
                raw_canceller_dut(const chain_numbers<S, Core>& n, const rate_setup& rs)
                : m_chain(make_chain<S, Core, false>(n, {rs.hop, rs.taps / rs.hop})) {}

                void process_block(const double* x, const double* y, double* e) noexcept {
                    m_chain->process_block(x, y, e);
                }

                catenae::canceller_reading<S, 1> canceller_reading() const noexcept {
                    return m_chain->canceller_reading();
                }

              private:
                std::unique_ptr<any_chain<S, Core>> m_chain;
            };


            /// The lifts the canceller's rescues have made since reset, its drop rescue's and its
            /// shadow's; a run whose path does not change should make none.
            template <typename Dut>
            std::uint32_t rescues(const Dut& dut) noexcept {
                return dut.canceller_reading().microphones[0].rescues;
            }


            /// A row's gate by the format and the rate (MuTap's `prec_gate`): the double column its
            /// certified gates, the float column float's.
            struct rate_pair {
                double at48;
                double at16;
            };

            struct prec_gate {
                rate_pair dbl;
                rate_pair flt;
            };

            template <typename S>
            double expected(const prec_gate& g, const rate_setup& rs) {
                const rate_pair& p = std::is_same<S, double>::value ? g.dbl : g.flt;
                return rs.native ? p.at48 : p.at16;
            }


            /// A row's reading, printed with its format and rate (MuTap's `measure`, which printed
            /// only under MUTAP_ITU_MEASURE).
            template <typename S>
            void measured(const char* row, const rate_setup& rs, double v) {
                std::printf("[ itu ] %s, %s at %.0f Hz: %.2f\n", row,
                            std::is_same<S, double>::value ? "double" : "float", rs.fs, v);
            }


            /// What a run sent and what echo reached the microphone, frame by frame.
            struct chain_run {
                std::vector<double> out;
                std::vector<double> echo;
            };


            /// A processor over the far end x, and the near end v where one is given, on the
            /// caller's scenario (MuTap's `run_chain_on`): whole hops alone.
            template <typename Dut>
            chain_run run_chain_on(echo_sim& sim, Dut& dut, const std::vector<double>& x,
                                   const std::vector<double>* v = nullptr) {
                const std::size_t b = sim.hop_size();
                chain_run         r;
                r.out.reserve(x.size());
                r.echo.reserve(x.size());
                for (std::size_t blk = 0; blk + 1 <= x.size() / b; ++blk) {
                    static_cast<void>(sim.step(&x[blk * b], v != nullptr ? &(*v)[blk * b] : nullptr, &dut));
                    r.out.insert(r.out.end(), sim.error_hop().begin(), sim.error_hop().end());
                    r.echo.insert(r.echo.end(), sim.echo_hop().begin(), sim.echo_hop().end());
                }
                return r;
            }


            /// The same on a fresh scenario over a fixed path (MuTap's `run_chain`).
            template <typename Dut>
            chain_run run_chain(Dut& dut, const std::vector<double>& path, std::size_t hop,
                                const std::vector<double>& x, const std::vector<double>* v = nullptr) {
                echo_sim sim(path, hop);
                return run_chain_on(sim, dut, x, v);
            }

        } // namespace itu

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_ITU_CHAIN_H
