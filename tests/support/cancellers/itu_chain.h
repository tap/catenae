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
// the meter is G.168's 35 ms one, unweighted, in dBm0. The two required rates run blocks of 256
// with 2048 taps at 48 kHz and 1024 at 16 kHz, 43 and 64 ms of path; the 16 kHz rooms are the
// 48 kHz ones through P.501's converter, unit energy again.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_ITU_CHAIN_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_ITU_CHAIN_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "cancellers/echo_scenario.h"
#include "cancellers/itu_signals.h"
#include "rooms/rir_cabin.h"
#include "rooms/rir_studio.h"

namespace catenae_test {

    namespace cancellers {

        namespace itu {

            /// One required rate and the geometry the rows run at it.
            struct rate_setup {
                double      fs;
                std::size_t block;
                std::size_t taps;
                bool        native; ///< whether the rooms are at this rate as written
            };

            inline constexpr rate_setup setup_48k{48000.0, 256, 2048, true};
            inline constexpr rate_setup setup_16k{16000.0, 256, 1024, false};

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


            /// A processor over the far end x on the scenario `sim`: the residual, block by block.
            template <typename Dut>
            std::vector<double> run_on(echo_sim& sim, Dut& dut, const std::vector<double>& x) {
                const std::size_t   b = sim.block_size();
                std::vector<double> out;
                out.reserve(x.size());
                for (std::size_t blk = 0; blk + 1 <= x.size() / b; ++blk) {
                    static_cast<void>(sim.step(&x[blk * b], nullptr, &dut));
                    out.insert(out.end(), sim.error_block().begin(), sim.error_block().end());
                }
                return out;
            }

        } // namespace itu

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_ITU_CHAIN_H
