/// @file guard_loop.h
/// @brief The howl guard's live loop: a `feedback_loop` around the guarded canceller and a gain,
/// one or two microphones in a modelled room, and the oracles the guard is measured against.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/support/guard_loop.h at c6ce7a7 (NOTICE.md), its loop built of
// catenae's stages:
//
//   mic_m(n)  = x_m(n) + sum_k F_m(t)[k] clip(feed(n - D' - k))
//   feed      = feedback_loop(mics, aux): K sum_m g_m e_m, times the guard's bus gain, plus the aux
//   reference = the feed of B + d frames ago, inside the loop
//
// MuTap's loop plays the chain's output D frames later (S1 480, S3 960) and gives the canceller the
// output of D - 32 frames ago, so that the room's direct path lands at tap 32. The loop here holds
// its feeds B - 1 frames in its FIFO, so the room is driven D' = D - (B - 1) frames behind them
// (417 at S1) and the loop's delay is d = D - B - 32 (384): the round trip is MuTap's, and the
// reference too. The loop period the loop writes into the guard's detector is B + d, 448 frames at
// S1 where MuTap's read D, 480, so its growth per pass is read over a pass 7 % shorter (at S3, 928
// against 960). F_m changes at `change_hop`: to `paths2` (a walk to another room) or to
// `change_scale` times F_m (a louder coupling).
//
// The canceller is MuTap's `pem_afc`: the Kalman core behind the speech prewhitening at the feedback
// preset, 1024 taps at hop 64, the 2-partition shadow, and the library's howl detector under the
// guard at the harness's ceiling (howl_runs.h). The forward chain is a `mix` of the
// residuals at the gain K; the aux channel, a backing track, reaches the feed without the
// canceller. An unguarded twin is the same canceller without the guard and without the shadow,
// which only the guard reads. Double precision, as MuTap's rows are: the claims are the
// algorithm's.
//
// THE ORACLES (they read the true room, never the guard's statistics):
//  * the 40 dB rule: a hop of a residual, before the guard's gain, at RMS 100 over the unit near
//    end; the residual is the microphone less the canceller's estimate, which the loop's workspace
//    holds between calls for the hop just run;
//  * misalignment: 10 log10(|F_m - F_hat_m|^2 / |F_m|^2) over the taps the filter covers;
//  * the burst oracle (howl_runs.h).
// MuTap's frozen-estimate margin, a transform of 2^15 points every 8 hops that its rows print and
// none gates, is not carried, nor its reverb slot, which the plate's battery has. Its frequency
// shift is the library's `frequency_shifter` behind the mix, which at a shift of 0 copies its input:
// MuTap's shifter turns an exact phase ramp, this one a rotation, and its pair is Gazsi's design where
// MuTap's is Niemitalo's, so a shifted row's figures are the library shifter's.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_GUARD_LOOP_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_GUARD_LOOP_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/closed_loop.h"
#include "cancellers/howl_materials.h"
#include "cancellers/howl_runs.h"
#include "cancellers/loop_battery.h"
#include "cancellers/rooms.h"
#include "catenae/feedback_loop.h"
#include "catenae/frequency_shifter.h"
#include "catenae/howl_guard.h"
#include "catenae/mix.h"
#include "rooms/rir_cabin.h"
#include "rooms/rir_hall.h"
#include "rooms/rir_rehearsal.h"
#include "rooms/rir_studio.h"

namespace catenae_test {

    namespace cancellers {

        /// The loop's hop.
        inline constexpr std::size_t guard_hop = 64;

        /// A room's taps and the canceller's: the first 21 ms of a room.
        inline constexpr std::size_t guard_taps = 1024;

        /// The canceller's partitions.
        inline constexpr std::size_t guard_partitions = guard_taps / guard_hop;

        /// Where the room's direct path lands in the canceller's filter.
        inline constexpr std::size_t guard_margin = 32;

        /// The rate.
        inline constexpr double guard_rate = 48000.0;

        /// The electrical round trips: S1, 10 ms, and S3, 20 ms.
        inline constexpr std::size_t guard_s1 = 480;
        inline constexpr std::size_t guard_s3 = 960;

        /// Hops between two readings of the misalignment.
        inline constexpr std::size_t guard_oracle_every = 8;

        /// The loop's largest delay, beyond S3's 864.
        inline constexpr std::size_t guard_max_delay = 1024;


        /// The loop's delay for a round trip of D frames: D - B - 32.
        constexpr std::size_t guard_loop_delay(std::size_t round_trip) {
            return round_trip - guard_hop - guard_margin;
        }


        /// The room's delay behind the feeds for a round trip of D frames: D - (B - 1).
        constexpr std::size_t guard_room_delay(std::size_t round_trip) {
            return round_trip - (guard_hop - 1);
        }


        /// Hops in `seconds`.
        constexpr std::size_t guard_hops_of(double seconds) {
            return static_cast<std::size_t>(seconds * guard_rate / static_cast<double>(guard_hop));
        }


        /// A hop's seconds.
        constexpr double guard_hop_s() {
            return static_cast<double>(guard_hop) / guard_rate;
        }


        /// The first 1024 taps of a 4096-tap fixture at unit energy, through the loudspeaker's band.
        inline std::vector<double> guard_fixture_window(const float* rir, std::size_t offset) {
            std::vector<double> f(rir + offset, rir + offset + guard_taps);
            double              energy = 0.0;
            for (const double v : f) {
                energy += v * v;
            }
            for (double& v : f) {
                v /= std::sqrt(energy);
            }
            return band_limited(f);
        }


        /// MuTap's `karaoke::room`: "cabin", "studio", "rehearsal" or "hall", the image-source
        /// fixtures; or "mtN", synthetic room N of 1024 taps; each through the loudspeaker's band.
        /// An unknown name is an empty path.
        inline std::vector<double> guard_room(const std::string& name) {
            if (name == "cabin") {
                return guard_fixture_window(rooms::cabin, 0);
            }
            if (name == "studio") {
                return guard_fixture_window(rooms::studio, 0);
            }
            if (name == "rehearsal") {
                return guard_fixture_window(rooms::rehearsal, 0);
            }
            if (name == "hall") {
                return guard_fixture_window(rooms::hall, 0);
            }
            if (name.size() > 2 && name.compare(0, 2, "mt") == 0) {
                const auto seed = static_cast<unsigned>(std::stoul(name.substr(2)));
                return band_limited(random_decaying_rir<double>(guard_taps, seed));
            }
            ADD_FAILURE() << "no room " << name;
            return {};
        }


        /// The exact limit's transform: 2^20 points on a host, as MuTap's; 2^15 under QEMU, whose heap
        /// holds that and not 2^20's 16 MB. The two differ by at most 0.035 dB over the rows' rooms
        /// (`howl_guard_loop.ExactLimitOnTheM55sGridIsTheHosts`).
#if defined(CATENAE_TEST_EMULATED)
        inline constexpr std::size_t guard_exact_bins = std::size_t{1} << 15;
#else
        inline constexpr std::size_t guard_exact_bins = std::size_t{1} << 20;
#endif


        /// The loop's open limit at round trip D: the phase-exact stable gain of the room alone.
        inline double guard_exact_db(const std::string& room, std::size_t round_trip) {
            return exact_msg_db(guard_room(room), round_trip, guard_exact_bins);
        }


        /// What one microphone's singer sings and the loudspeaker carries.
        struct guard_material {
            howl_material mat    = howl_material::voiced;
            bool          aux    = false; ///< the backing track into the loudspeaker
            double        aux_db = -12.0; ///< its level over the unit singer's
        };


        /// Its name, as MuTap's rows print it.
        inline std::string guard_material_name(const guard_material& m) {
            const std::string s = howl_material_name(m.mat);
            return m.aux ? s + "+aux" : s;
        }


        /// The singer at `seed` over n frames, as a stream.
        inline howl_material_stream guard_singer(const guard_material& m, std::size_t n, unsigned seed) {
            return howl_material_stream(m.mat, n, seed);
        }


        /// The backing track: white noise at unit RMS, 120,000 frames read cyclically.
        inline cyclic_white_stream guard_backing_track(unsigned seed) {
            return cyclic_white_stream(120000, seed + 777);
        }


        /// The guard under the canceller, the library's detector beneath it.
        template <typename S, std::size_t Mics>
        using guard_type = catenae::howl_guard<S, Mics>;

        /// MuTap's `pem_afc` with the Kalman core, 1024 taps, its shadow and the guard.
        template <typename S, std::size_t Mics>
        using guarded_canceller = catenae::canceller<S, 1, Mics, guard_hop, guard_partitions, catenae::kalman,
                                                     speech_whitening<S>, guard_type<S, Mics>>;

        /// The same without the guard and its shadow: an unguarded twin.
        template <typename S, std::size_t Mics>
        using unguarded_canceller = catenae::canceller<S, 1, Mics, guard_hop, guard_partitions, catenae::kalman,
                                                       speech_whitening<S>, catenae::no_guard, 0>;

        /// The forward chain: the residuals summed at the gain K, then the library's frequency
        /// shifter, MuTap's decorrelator slot; at a shift of 0 it copies its input, latency 0.
        template <typename S, std::size_t Mics>
        auto guard_forward_of(double gain_db, double shift_hz) {
            catenae::mix_design<S, 1 + 2 * Mics, 1> d{};
            for (std::size_t m = 0; m < Mics; ++m) {
                d.matrix[1 + m] = static_cast<S>(std::pow(10.0, gain_db / 20.0));
            }
            d.ramp_frames = 0;
            const auto shifter =
                catenae::frequency_shifter<S, 1>::from_spec(catenae::frequency_shifter_spec<S>{}
                                                                .with_sample_rate(static_cast<S>(guard_rate))
                                                                .with_shift_hz(static_cast<S>(shift_hz)));
            if (!shifter) {
                ADD_FAILURE() << "no shifter of " << shift_hz << " Hz";
            }
            return catenae::mix<S, 1 + 2 * Mics, 1>(d) | shifter.value();
        }

        /// Its type.
        template <typename S, std::size_t Mics>
        using guard_forward = decltype(guard_forward_of<S, Mics>(0.0, 0.0));


        /// The guard's policy as the rows set it: MuTap's defaults, the host's cap where one is
        /// given, and whether a verdict lost in probation strikes.
        template <typename S>
        catenae::howl_guard_policy<S> guard_policy(bool capped, double cap_db, bool lost_strikes = true) {
            return catenae::howl_guard_policy<S>::defaults()
                .with_capped(capped)
                .with_cap_db(capped ? static_cast<S>(cap_db) : S(0))
                .with_lost_in_probation_strikes(lost_strikes);
        }


        /// The live loop (the file's comment), `Mics` microphones, guarded or a twin.
        template <typename S, std::size_t Mics, bool Guarded = true>
        class guard_loop {
          public:
            using canceller_type =
                std::conditional_t<Guarded, guarded_canceller<S, Mics>, unguarded_canceller<S, Mics>>;
            using forward_type = guard_forward<S, Mics>;
            using loop_type    = catenae::feedback_loop<canceller_type, forward_type, guard_max_delay, 1>;
            using reading_type = typename canceller_type::reading_type;

            /// The loop's room, round trip, gain and backing track, and the guard's policy.
            struct config {
                std::vector<std::vector<double>> paths;  ///< F_m before the change, 1024 taps each
                std::vector<std::vector<double>> paths2; ///< F_m after it; empty, `change_scale` F_m
                double                           change_scale  = 1.0;
                long                             change_hop    = -1; ///< below 0, no change
                std::size_t                      round_trip    = guard_s1;
                double                           gain_db       = 0.0;   ///< K
                double                           aux_db        = -12.0; ///< the backing track's level
                double                           speaker_limit = 1000.0;
                double                           shift_hz      = 0.0; ///< the forward path's shift; 0 none
                catenae::howl_guard_policy<S>    policy        = catenae::howl_guard_policy<S>::defaults();
            };

            explicit guard_loop(config cfg)
            : m_cfg(std::move(cfg))
            , m_loop(make_loop(m_cfg))
            , m_st(std::make_unique<typename loop_type::state>())
            , m_ws(std::make_unique<typename loop_type::workspace>())
            , m_hist(history, 0.0)
            , m_y(Mics * guard_hop, S(0))
            , m_in(guard_hop * (Mics + 1), S(0))
            , m_out(guard_hop, S(0))
            , m_acc(guard_hop, 0.0)
            , m_fhat(guard_taps, S(0))
            , m_t(history) {
                if (m_cfg.paths.size() != Mics) {
                    ADD_FAILURE() << "a guard loop of " << Mics << " microphones given " << m_cfg.paths.size()
                                  << " paths";
                }
                if (m_loop.design().delay != guard_loop_delay(m_cfg.round_trip)) {
                    ADD_FAILURE() << "the loop's delay is " << m_loop.design().delay;
                }
                set_gain_db(m_cfg.gain_db);
                m_loop.reset(*m_st);
            }

            /// The forward gain K, in dB, from the next hop.
            void set_gain_db(double k_db) {
                m_cfg.gain_db = k_db;
                catenae::mix_design<S, 1 + 2 * Mics, 1> d{};
                for (std::size_t m = 0; m < Mics; ++m) {
                    d.matrix[1 + m] = static_cast<S>(std::pow(10.0, k_db / 20.0));
                }
                d.ramp_frames = 0;
                catenae::apply_design<0>(m_loop.forward(), d);
            }

            /// The loop.
            const loop_type& loop() const {
                return m_loop;
            }

            /// The hops run.
            long hop() const {
                return m_blk;
            }

            /// The canceller's reading after the last hop.
            reading_type reading() const {
                return canceller_type::reading(loop_type::canceller_state(*m_st));
            }

            /// The guard's soundcheck from the next hop.
            void begin_soundcheck() {
                m_loop.canceller().begin_soundcheck(loop_type::canceller_state(*m_st));
            }

            /// The soundcheck's end, and its suggested thresholds applied where `apply` is set and
            /// a microphone sampled a hop.
            void end_soundcheck(bool apply) {
                m_loop.canceller().end_soundcheck(loop_type::canceller_state(*m_st));
                if (!apply) {
                    return;
                }
                const reading_type r    = reading();
                auto               howl = m_loop.canceller().design().guard();
                for (std::size_t m = 0; m < Mics; ++m) {
                    const auto& sc = r.microphones[m].guard.soundcheck;
                    if (sc.hops > 0) {
                        howl = howl.with_thresholds(m, sc.d_db, sc.a_db);
                    }
                }
                m_loop.canceller().set_design(m_loop.canceller().design().with_guard(howl));
            }

            /// One hop: x holds `Mics` pointers to a hop of near end each, `aux` a hop of the
            /// backing track at unit RMS or null. @return the largest RMS over the microphones'
            /// residuals before the guard's gain, infinite once one is not finite.
            double step(const double* const* x, const double* aux) {
                const bool        changed = m_cfg.change_hop >= 0 && m_blk >= m_cfg.change_hop;
                const std::size_t base    = m_t - guard_room_delay(m_cfg.round_trip);
                for (std::size_t m = 0; m < Mics; ++m) {
                    const std::vector<double>& f     = path(m, changed);
                    const double               scale = (changed && m_cfg.paths2.empty()) ? m_cfg.change_scale : 1.0;
                    std::fill(m_acc.begin(), m_acc.end(), 0.0);
                    for (std::size_t k = 0; k < guard_taps; ++k) {
                        const double fk = scale * f[k];
                        for (std::size_t i = 0; i < guard_hop; ++i) {
                            m_acc[i] += fk * m_hist[(base + i - k) & mask];
                        }
                    }
                    for (std::size_t i = 0; i < guard_hop; ++i) {
                        m_y[m * guard_hop + i]   = static_cast<S>(x[m][i] + m_acc[i]);
                        m_in[i * (Mics + 1) + m] = m_y[m * guard_hop + i];
                    }
                }
                const double g = std::pow(10.0, m_cfg.aux_db / 20.0);
                for (std::size_t i = 0; i < guard_hop; ++i) {
                    m_in[i * (Mics + 1) + Mics] = aux != nullptr ? static_cast<S>(g * aux[i]) : S(0);
                }
                static_cast<void>(m_loop.run(*m_st, *m_ws, catenae::span<const S>(m_in.data(), m_in.size()),
                                             catenae::span<S>(m_out.data(), m_out.size())));
                const double lim = m_cfg.speaker_limit;
                for (std::size_t i = 0; i < guard_hop; ++i) {
                    double s = static_cast<double>(m_out[i]);
                    if (!(s >= -lim)) { // NaN too
                        s = -lim;
                    }
                    if (s > lim) {
                        s = lim;
                    }
                    m_hist[(m_t + i) & mask] = s;
                }
                m_t += guard_hop;
                ++m_blk;
                double worst = 0.0;
                for (std::size_t m = 0; m < Mics; ++m) {
                    const double r = residual_rms(m);
                    worst          = std::max(worst, std::isfinite(r) ? r : std::numeric_limits<double>::infinity());
                }
                return worst;
            }

            /// Microphone m's residual RMS over the last hop, before the guard's gain: the
            /// microphone less the estimate in the loop's workspace.
            double residual_rms(std::size_t m) const {
                constexpr std::size_t mid = 1 + 2 * Mics;
                double                acc = 0.0;
                for (std::size_t i = 0; i < guard_hop; ++i) {
                    const S      estimate = m_ws->between[i * mid + 1 + Mics + m];
                    const S      e        = m_y[m * guard_hop + i] - estimate;
                    const double v        = static_cast<double>(e);
                    acc += v * v;
                }
                return std::sqrt(acc / static_cast<double>(guard_hop));
            }

            /// Microphone m's misalignment over the taps its filter covers, dB.
            double misalignment_db(std::size_t m) {
                const bool changed = m_cfg.change_hop >= 0 && m_blk >= m_cfg.change_hop;
                canceller_type::path(loop_type::canceller_state(*m_st), m_ws->canceller, m, 0,
                                     catenae::span<S>(m_fhat.data(), m_fhat.size()));
                const std::vector<double>& f     = path(m, changed);
                const double               scale = (changed && m_cfg.paths2.empty()) ? m_cfg.change_scale : 1.0;
                double                     num   = 0.0;
                double                     den   = 0.0;
                for (std::size_t i = 0; i + guard_margin < guard_taps; ++i) {
                    const double fi = scale * f[i];
                    const double d  = fi - static_cast<double>(m_fhat[i + guard_margin]);
                    num += d * d;
                    den += fi * fi;
                }
                return 10.0 * std::log10(num / den + 1e-300);
            }

          private:
            static constexpr std::size_t history = std::size_t{1} << 13;
            static constexpr std::size_t mask    = history - 1;

            /// The canceller of the feedback preset with its guard, and the loop around it.
            static loop_type make_loop(const config& c) {
                using canceller_spec = typename canceller_type::spec_type;
                canceller_spec spec  = canceller_spec::feedback(static_cast<S>(guard_rate), guard_hop);
                if constexpr (Guarded) {
                    using guard_spec = typename guard_type<S, Mics>::spec_type;
                    spec             = spec.with_guard(
                        guard_spec::defaults().with_policy(c.policy).with_detector(harness_detector<S>()));
                }
                const canceller_type         canceller = canceller_type::from_spec(spec).value();
                catenae::mix_design<S, 1, 1> aux{};
                aux.matrix[0]   = S(1);
                aux.ramp_frames = 0;
                const typename loop_type::spec_type loop_spec{
                    static_cast<S>(guard_rate),
                    static_cast<S>(static_cast<double>(guard_loop_delay(c.round_trip)) / guard_rate), aux, true};
                return loop_type::from_spec(loop_spec, canceller, guard_forward_of<S, Mics>(0.0, c.shift_hz)).value();
            }

            const std::vector<double>& path(std::size_t m, bool changed) const {
                return (changed && !m_cfg.paths2.empty()) ? m_cfg.paths2[m] : m_cfg.paths[m];
            }

            config                                         m_cfg;
            loop_type                                      m_loop;
            std::unique_ptr<typename loop_type::state>     m_st;
            std::unique_ptr<typename loop_type::workspace> m_ws;
            std::vector<double>                            m_hist; ///< the clipped feeds, a ring
            std::vector<S>                                 m_y;    ///< the hop's microphones, by microphone
            std::vector<S>                                 m_in;   ///< the loop's input, interleaved
            std::vector<S>                                 m_out;  ///< its feeds
            std::vector<double>                            m_acc;
            std::vector<S>                                 m_fhat;
            std::size_t                                    m_t   = 0;
            long                                           m_blk = 0;
        };

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_GUARD_LOOP_H
