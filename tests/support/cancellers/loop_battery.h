/// @file loop_battery.h
/// @brief What the closed-loop batteries share: MuTap's loop of room 5 at block 64, the canceller
/// without prewhitening its baseline is, the prewhitened cancellers MuTap's `pem_afc` runs at its
/// defaults, and the protocol a claim converges and probes them by.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/test_closed_loop.cpp and tests/test_pem_afc.cpp at c6ce7a7
// (NOTICE.md). A claim is a median over the seed sets (rooms.h) and runs in a claims image alone;
// the same source built without CATENAE_TEST_CLAIMS is its canary, one seed, in the canceller's
// image, which checks that a leg's arithmetic tracks the host's rather than the claim. A canary is
// a long check (battery.h). The loop's canceller is `canceller_dut` in the loop's own format, its
// numbers MuTap's: `pem_afc`'s defaults are the NLMS core's at block 64 with 4 partitions behind
// the speech prewhitening's.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_LOOP_BATTERY_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_LOOP_BATTERY_H

#include <cstddef>
#include <cstdio>
#include <vector>

#include "cancellers/battery.h"
#include "cancellers/closed_loop.h"
#include "cancellers/echo_scenario.h"
#include "cancellers/rooms.h"
#include "catenae/canceller.h"

#if defined(CATENAE_TEST_CLAIMS)
#define CATENAE_TEST_CANCELLER_CLAIMS 1
#else
#define CATENAE_TEST_CANCELLER_CLAIMS 0
#endif

namespace catenae_test {

    namespace cancellers {

        /// The loop's block.
        inline constexpr std::size_t loop_block = 64;

        /// The room's length, 4 partitions of 64.
        inline constexpr std::size_t loop_taps = 256;

        /// Synthetic room `seed` of 256 taps, raw or through the loudspeaker's band.
        template <typename Sample>
        std::vector<Sample> test_room(bool banded, unsigned seed = 5) {
            std::vector<Sample> path = random_decaying_rir<Sample>(loop_taps, seed);
            return banded ? band_limited(path) : path;
        }


        /// The loop over `path` at block 64, its forward delay two blocks.
        template <typename Sample>
        typename closed_loop_sim<Sample>::config loop_config(const std::vector<Sample>& path, double gain_db = 0.0) {
            typename closed_loop_sim<Sample>::config cfg;
            cfg.feedback_path   = path;
            cfg.block_size      = loop_block;
            cfg.forward_delay   = 2 * loop_block;
            cfg.forward_gain_db = gain_db;
            return cfg;
        }


        /// The canceller without prewhitening, MuTap's `partitioned_fdaf` at block 64.
        template <typename S>
        using naive_stage = catenae::canceller<S, 1, 1, loop_block, loop_taps / loop_block, catenae::nlms>;

        /// Its numbers: MuTap's defaults with no relative regularization, the regularization fixed
        /// as its baseline pins it, so that the baseline is the bias unmitigated.
        template <typename S>
        catenae::canceller_numbers<S, catenae::nlms> naive_numbers() {
            catenae::canceller_numbers<S, catenae::nlms> n = nlms_defaults<S>();
            n.relative_regularization                      = S(0);
            return n;
        }


        /// MuTap's speech predictor at its defaults: order 16, a ridge of 1e-4, a window of 1024
        /// frames, lags of 32 to 400, a largest gain of 0.9 and a voicing of 0.3.
        template <typename S>
        using speech_whitening = catenae::speech_prewhitening<S, 16, 400, 1024>;

        /// Its numbers.
        template <typename S>
        catenae::prewhitening_numbers<S> speech_numbers() {
            return {16u, S(1e-4), 1024u, 32u, 400u, S(0.9), S(0.3), S(0)};
        }


        /// MuTap's warped predictor at its defaults: order 16, a ridge of 1e-4, a window of 1024
        /// frames and a warping of 0.5.
        template <typename S>
        using warped_whitening = catenae::warped_prewhitening<S, 16, 1024>;

        /// Its numbers.
        template <typename S>
        catenae::prewhitening_numbers<S> warped_numbers() {
            return {16u, S(1e-4), 1024u, 0u, 0u, S(0), S(0), S(0.5)};
        }


        /// MuTap's `pem_afc` at its defaults at block 64: the NLMS core behind the speech
        /// prewhitening.
        template <typename S>
        using pem_stage =
            catenae::canceller<S, 1, 1, loop_block, loop_taps / loop_block, catenae::nlms, speech_whitening<S>>;

        /// The same behind the warped prewhitening, its step scaled by the IPC, as MuTap pairs them.
        template <typename S>
        using warped_stage =
            catenae::canceller<S, 1, 1, loop_block, loop_taps / loop_block, catenae::nlms, warped_whitening<S>>;

        /// The loop's naive canceller, its relative regularization `relative` (0, the baseline's).
        template <typename S>
        canceller_dut<naive_stage<S>> naive_dut(S relative = S(0)) {
            catenae::canceller_numbers<S, catenae::nlms> n = naive_numbers<S>();
            n.relative_regularization                      = relative;
            return canceller_dut<naive_stage<S>>(naive_stage<S>{naive_stage<S>::design_type::from_table(n)});
        }


        /// The loop's `pem_afc` at its defaults.
        template <typename S>
        canceller_dut<pem_stage<S>> pem_dut() {
            return canceller_dut<pem_stage<S>>(
                pem_stage<S>{pem_stage<S>::design_type::from_table(nlms_defaults<S>(), speech_numbers<S>())});
        }


        /// The loop's warped canceller, its step scaled by the IPC unless `ipc` is false.
        template <typename S>
        canceller_dut<warped_stage<S>> warped_dut(bool ipc = true) {
            catenae::canceller_numbers<S, catenae::nlms> n = nlms_defaults<S>();
            n.ipc_step_scaling                             = ipc;
            return canceller_dut<warped_stage<S>>(
                warped_stage<S>{warped_stage<S>::design_type::from_table(n, warped_numbers<S>())});
        }


        /// The Kalman core at MuTap's defaults behind the speech prewhitening, MuTap's
        /// `pem_afc<Sample, speech_predictor, partitioned_fdkf>`.
        template <typename S>
        using kalman_pem_stage =
            catenae::canceller<S, 1, 1, loop_block, loop_taps / loop_block, catenae::kalman, speech_whitening<S>>;

        /// The same behind the warped prewhitening.
        template <typename S>
        using kalman_warped_stage =
            catenae::canceller<S, 1, 1, loop_block, loop_taps / loop_block, catenae::kalman, warped_whitening<S>>;

        /// The loop's Kalman canceller, its transient floor `floor` (0, MuTap's default: off).
        template <typename S>
        canceller_dut<kalman_pem_stage<S>> kalman_pem_dut(S floor = S(0)) {
            catenae::canceller_numbers<S> n = kalman_defaults<S>();
            n.transient_floor               = floor;
            return canceller_dut<kalman_pem_stage<S>>(
                kalman_pem_stage<S>{kalman_pem_stage<S>::design_type::from_table(n, speech_numbers<S>())});
        }


        /// The loop's Kalman canceller behind the warped prewhitening.
        template <typename S>
        canceller_dut<kalman_warped_stage<S>> kalman_warped_dut() {
            return canceller_dut<kalman_warped_stage<S>>(kalman_warped_stage<S>{
                kalman_warped_stage<S>::design_type::from_table(kalman_defaults<S>(), warped_numbers<S>())});
        }


        /// `dut` through the loop over `path` at `gain_db` on the near end v, block by block.
        template <typename Dut, typename Sample>
        void converge(Dut& dut, const std::vector<Sample>& path, double gain_db, const std::vector<Sample>& v) {
            closed_loop_sim<Sample> sim(loop_config(path, gain_db));
            for (std::size_t blk = 0; blk < v.size() / loop_block; ++blk) {
                sim.step(&v[blk * loop_block], &dut);
            }
        }


        /// Whether a copy of `converged` howls in the loop over `path` at `gain_db` on v.
        template <typename Dut, typename Sample>
        bool howls_with(const std::vector<Sample>& path, const Dut& converged, double gain_db,
                        const std::vector<Sample>& v) {
            closed_loop_sim<Sample> sim(loop_config(path, gain_db));
            Dut                     probe = converged;
            return loop_howls(sim, &probe, v);
        }


        /// One seed set of a prewhitened scene: whether it howls 3 dB under the bound and 1 dB
        /// over it, and its added stable gain over the bound.
        struct pem_run {
            bool   howls_at_minus3 = false;
            bool   howls_at_plus1  = false;
            double asg             = 0.0;
        };

        /// Set `set` of `material` through `dut`: converged 1500 blocks at the bound less 6 dB on
        /// seed 2 of the set, probed 400 blocks on seed 12, the gain searched from the bound plus
        /// `lo_off` to it plus 25 dB.
        template <typename Sample, typename Dut, typename Material>
        pem_run run_pem(const std::vector<Sample>& path, unsigned set, Dut dut, Material material,
                        double lo_off = -12.0) {
            const double open_msg = theoretical_msg_db(path);
            converge(dut, path, open_msg - 6.0, material(1500 * loop_block, seed_in_set(2, set)));
            const std::vector<Sample> v_probe = material(400 * loop_block, seed_in_set(12, set));
            pem_run                   r;
            r.howls_at_minus3 = howls_with(path, dut, open_msg - 3.0, v_probe);
            r.howls_at_plus1  = howls_with(path, dut, open_msg + 1.0, v_probe);
            r.asg = measured_msg_db<Sample>(loop_config(path), &dut, v_probe, open_msg + lo_off, open_msg + 25.0, 0.5)
                    - open_msg;
            return r;
        }


        /// `dut`'s added stable gain on `material`, set `set` of room `path`: converged 1500 blocks
        /// at the bound less 6 dB on seed 2 of the set, probed 600 blocks on seed 12 from the bound
        /// less 15 dB to it plus 25 (MuTap's `converge_and_measure`).
        template <typename Sample, typename Dut, typename Material>
        double asg_of(Dut dut, const std::vector<Sample>& path, unsigned set, Material material) {
            const double open_msg = theoretical_msg_db(path);
            converge(dut, path, open_msg - 6.0, material(1500 * loop_block, seed_in_set(2, set)));
            const std::vector<Sample> v_probe = material(600 * loop_block, seed_in_set(12, set));
            return measured_msg_db<Sample>(loop_config(path), &dut, v_probe, open_msg - 15.0, open_msg + 25.0, 0.5)
                   - open_msg;
        }


        /// A set of values and their median, printed as a "[ canceller loop ]" line.
        inline void print_values(const char* what, const std::vector<double>& values) {
            std::printf("[ canceller loop ] %s:", what);
            for (const double v : values) {
                std::printf(" %+.2f", v);
            }
            std::printf("; median %+.2f\n", median(values));
        }

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_LOOP_BATTERY_H
