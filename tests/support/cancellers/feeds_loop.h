/// @file feeds_loop.h
/// @brief Several feeds: a `feedback_loop` whose forward chain fans one bus out to `Feeds`
/// loudspeakers, each behind a monitor gain and a frequency shifter of its own, one microphone
/// hearing each through a path of its own; and the measurements of the design's 7.7.
//
// Copyright 2026 Timothy Place
//
//   mic(n)    = x(n) + sum_r sum_k F_r[k] clip(feed_r(n - D' - k))
//   feed_r    = shift_r(g_r K e)       the monitor mix g_r, then the feed's own shift
//   reference = the feeds of B + d frames ago, inside the loop
//
// The loop is guard_loop.h's at a round trip of S1 without the guard: the canceller is the
// feedback preset, the Kalman core or the NLMS core behind the speech prewhitening, 1024 taps at
// hop 64, of `Feeds` references and one microphone; the forward chain is a `mix` of the residual
// into the feeds at g_r K, then a `frequency_shifter` per feed (a `parallel` of two, aligned by
// the caller: a shifter has no exact latency, and the two arms share one nominal). A shift of 0
// copies its feed, so two feeds of equal gain and no shift are one signal.
//
// The feeds of one bus are correlated: with their shifts equal the paths are not unique (Sondhi,
// Morgan and Hall 1995), and the canceller can cancel the sum it hears while it misidentifies
// each path. What it measures, each from the true room and never from the canceller's statistics:
//  * the misalignment of path r, 10 log10(|F_r - F_hat_r|^2 / |F_r|^2), and of the sum the mix
//    plays, 10 log10(|sum_r g_r (F_r - F_hat_r)|^2 / |sum_r g_r F_r|^2), over the taps the filter
//    covers, as guard_loop.h's;
//  * whether a hop's residual reaches RMS 100 over the unit near end, the 40 dB rule;
//  * the stable gain, bisected on copies of a converged loop, each adapting as it runs, and the
//    same of a loop whose canceller holds 0, what the shifts give alone.
// A loop is reproducible: its state is copied whole, the room's history with it.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_FEEDS_LOOP_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_FEEDS_LOOP_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/guard_loop.h"
#include "cancellers/guard_runs.h"
#include "catenae/feedback_loop.h"
#include "catenae/frequency_shifter.h"
#include "catenae/mix.h"
#include "catenae/parallel.h"

namespace catenae_test {

    namespace cancellers {

        /// A mono shifter of `hz` at the loop's rate.
        template <typename S>
        catenae::frequency_shifter<S, 1> feeds_shifter(double hz) {
            const auto made =
                catenae::frequency_shifter<S, 1>::from_spec(catenae::frequency_shifter_spec<S>{}
                                                                .with_sample_rate(static_cast<S>(guard_rate))
                                                                .with_shift_hz(static_cast<S>(hz)));
            if (!made) {
                ADD_FAILURE() << "no shifter of " << hz << " Hz";
            }
            return made.value();
        }


        /// The feeds' shifters: one, or two side by side.
        template <typename S, std::size_t Feeds>
        struct feeds_shifters;

        template <typename S>
        struct feeds_shifters<S, 1> {
            using type = catenae::frequency_shifter<S, 1>;

            static type make(const std::array<double, 1>& hz) {
                return feeds_shifter<S>(hz[0]);
            }
        };

        template <typename S>
        struct feeds_shifters<S, 2> {
            using type = catenae::parallel<catenae::frequency_shifter<S, 1>, catenae::frequency_shifter<S, 1>,
                                           catenae::align::by_caller>;

            static type make(const std::array<double, 2>& hz) {
                return type{feeds_shifter<S>(hz[0]), feeds_shifter<S>(hz[1])};
            }
        };


        /// The monitor mix: the residual into feed r at g_r K, nothing of the references or the
        /// estimate.
        template <typename S, std::size_t Feeds>
        catenae::mix_design<S, Feeds + 2, Feeds> feeds_mix(double gain_db, const std::array<double, Feeds>& g) {
            catenae::mix_design<S, Feeds + 2, Feeds> d{};
            const double                             k = std::pow(10.0, gain_db / 20.0);
            for (std::size_t r = 0; r < Feeds; ++r) {
                d.matrix[r * (Feeds + 2) + Feeds] = static_cast<S>(g[r] * k);
            }
            d.ramp_frames = 0;
            return d;
        }


        /// The loop of `Feeds` feeds, its canceller of `Core`.
        template <typename S, typename Core, std::size_t Feeds>
        class feeds_loop {
          public:
            using canceller_type = catenae::canceller<S, Feeds, 1, guard_hop, guard_partitions, Core,
                                                      speech_whitening<S>, catenae::no_guard, 0>;
            using forward_type   = decltype(std::declval<catenae::mix<S, Feeds + 2, Feeds>>()
                                          | std::declval<typename feeds_shifters<S, Feeds>::type>());
            using loop_type      = catenae::feedback_loop<canceller_type, forward_type, guard_max_delay, 0>;
            static constexpr std::size_t feeds_n = Feeds; ///< its feeds

            /// The room, the round trip, the gain, the monitor mix and the shifts.
            struct config {
                std::array<std::vector<double>, Feeds> paths; ///< F_r, 1024 taps each
                std::size_t                            round_trip = guard_s1;
                double                                 gain_db    = 0.0; ///< K
                std::array<double, Feeds>              mix{};            ///< g_r, linear
                std::array<double, Feeds>              shift_hz{};       ///< each feed's shift
                double                                 speaker_limit = 1000.0;
                bool                                   adapt         = true; ///< false: the canceller holds 0
            };

            explicit feeds_loop(config cfg)
            : m_cfg(std::move(cfg))
            , m_loop(make_loop(m_cfg))
            , m_st(std::make_unique<typename loop_type::state>())
            , m_ws(std::make_unique<typename loop_type::workspace>())
            , m_hist(Feeds * history, 0.0)
            , m_x(guard_hop, 0.0)
            , m_y(guard_hop, S(0))
            , m_out(guard_hop * Feeds, S(0))
            , m_acc(guard_hop, 0.0)
            , m_fhat(Feeds, std::vector<S>(guard_taps, S(0)))
            , m_t(history) {
                if (m_loop.design().delay != guard_loop_delay(m_cfg.round_trip)) {
                    ADD_FAILURE() << "the loop's delay is " << m_loop.design().delay;
                }
                m_loop.reset(*m_st);
            }

            feeds_loop(const feeds_loop& other)
            : m_cfg(other.m_cfg)
            , m_loop(other.m_loop)
            , m_st(std::make_unique<typename loop_type::state>(*other.m_st))
            , m_ws(std::make_unique<typename loop_type::workspace>(*other.m_ws))
            , m_hist(other.m_hist)
            , m_x(other.m_x)
            , m_y(other.m_y)
            , m_out(other.m_out)
            , m_acc(other.m_acc)
            , m_fhat(other.m_fhat)
            , m_t(other.m_t)
            , m_blk(other.m_blk) {}

            feeds_loop& operator=(const feeds_loop&) = delete;

            /// The forward gain K, in dB, and the monitor mix, from the next hop.
            void set_mix(double gain_db, const std::array<double, Feeds>& g) {
                m_cfg.gain_db = gain_db;
                m_cfg.mix     = g;
                catenae::apply_design<0>(m_loop.forward(), feeds_mix<S, Feeds>(gain_db, g));
            }

            /// The forward gain K alone.
            void set_gain_db(double gain_db) {
                set_mix(gain_db, m_cfg.mix);
            }

            /// The room's paths, from the next hop.
            void set_paths(const std::array<std::vector<double>, Feeds>& paths) {
                m_cfg.paths = paths;
            }

            /// The configuration.
            const config& cfg() const {
                return m_cfg;
            }

            /// The hops run.
            long hop() const {
                return m_blk;
            }

            /// One hop of the near end x at unit RMS. @return the residual's RMS over the hop,
            /// infinite once it is not finite.
            double step(const double* x) {
                const std::size_t base = m_t - guard_room_delay(m_cfg.round_trip);
                std::fill(m_acc.begin(), m_acc.end(), 0.0);
                for (std::size_t r = 0; r < Feeds; ++r) {
                    const std::vector<double>& f    = m_cfg.paths[r];
                    const double*              hist = m_hist.data() + r * history;
                    for (std::size_t k = 0; k < guard_taps; ++k) {
                        const double fk = f[k];
                        for (std::size_t i = 0; i < guard_hop; ++i) {
                            m_acc[i] += fk * hist[(base + i - k) & mask];
                        }
                    }
                }
                for (std::size_t i = 0; i < guard_hop; ++i) {
                    m_x[i] = x[i];
                    m_y[i] = static_cast<S>(x[i] + m_acc[i]);
                }
                static_cast<void>(m_loop.run(*m_st, *m_ws, catenae::span<const S>(m_y.data(), m_y.size()),
                                             catenae::span<S>(m_out.data(), m_out.size())));
                const double lim = m_cfg.speaker_limit;
                for (std::size_t i = 0; i < guard_hop; ++i) {
                    for (std::size_t r = 0; r < Feeds; ++r) {
                        double s = static_cast<double>(m_out[i * Feeds + r]);
                        if (!(s >= -lim)) { // NaN too
                            s = -lim;
                        }
                        if (s > lim) {
                            s = lim;
                        }
                        m_hist[r * history + ((m_t + i) & mask)] = s;
                    }
                }
                m_t += guard_hop;
                ++m_blk;
                const double rms = residual_rms();
                return std::isfinite(rms) ? rms : std::numeric_limits<double>::infinity();
            }

            /// The residual's RMS over the last hop: the microphone less the estimate the loop's
            /// workspace holds for the hop just run.
            double residual_rms() const {
                constexpr std::size_t mid = Feeds + 2;
                double                acc = 0.0;
                for (std::size_t i = 0; i < guard_hop; ++i) {
                    const S      estimate = m_ws->between[i * mid + Feeds + 1];
                    const double e        = static_cast<double>(m_y[i] - estimate);
                    acc += e * e;
                }
                return std::sqrt(acc / static_cast<double>(guard_hop));
            }

            /// The feedback the canceller left over the last hop, the residual less the near end,
            /// its RMS.
            double feedback_rms() const {
                constexpr std::size_t mid = Feeds + 2;
                double                acc = 0.0;
                for (std::size_t i = 0; i < guard_hop; ++i) {
                    const S      estimate = m_ws->between[i * mid + Feeds + 1];
                    const double f        = static_cast<double>(m_y[i] - estimate) - m_x[i];
                    acc += f * f;
                }
                return std::sqrt(acc / static_cast<double>(guard_hop));
            }

            /// Path r's misalignment, dB.
            double misalignment_db(std::size_t r) {
                read_paths();
                double num = 0.0;
                double den = 0.0;
                for (std::size_t i = 0; i + guard_margin < guard_taps; ++i) {
                    const double fi = m_cfg.paths[r][i];
                    const double d  = fi - static_cast<double>(m_fhat[r][i + guard_margin]);
                    num += d * d;
                    den += fi * fi;
                }
                return 10.0 * std::log10(num / den + 1e-300);
            }

            /// The misalignment of the sum the monitor mix plays, dB.
            double sum_misalignment_db() {
                read_paths();
                double num = 0.0;
                double den = 0.0;
                for (std::size_t i = 0; i + guard_margin < guard_taps; ++i) {
                    double f = 0.0;
                    double d = 0.0;
                    for (std::size_t r = 0; r < Feeds; ++r) {
                        const double fi = m_cfg.mix[r] * m_cfg.paths[r][i];
                        f += fi;
                        d += fi - m_cfg.mix[r] * static_cast<double>(m_fhat[r][i + guard_margin]);
                    }
                    num += d * d;
                    den += f * f;
                }
                return 10.0 * std::log10(num / den + 1e-300);
            }

          private:
            static constexpr std::size_t history = std::size_t{1} << 13;
            static constexpr std::size_t mask    = history - 1;

            static loop_type make_loop(const config& c) {
                using canceller_spec = typename canceller_type::spec_type;
                const canceller_type canceller =
                    canceller_type::from_spec(
                        canceller_spec::feedback(static_cast<S>(guard_rate), guard_hop).with_adapt(c.adapt))
                        .value();
                const typename loop_type::spec_type loop_spec{
                    static_cast<S>(guard_rate),
                    static_cast<S>(static_cast<double>(guard_loop_delay(c.round_trip)) / guard_rate), true};
                const forward_type forward = catenae::mix<S, Feeds + 2, Feeds>{feeds_mix<S, Feeds>(c.gain_db, c.mix)}
                                             | feeds_shifters<S, Feeds>::make(c.shift_hz);
                return loop_type::from_spec(loop_spec, canceller, forward).value();
            }

            void read_paths() {
                for (std::size_t r = 0; r < Feeds; ++r) {
                    canceller_type::path(loop_type::canceller_state(*m_st), m_ws->canceller, 0, r,
                                         catenae::span<S>(m_fhat[r].data(), m_fhat[r].size()));
                }
            }

            config                                         m_cfg;
            loop_type                                      m_loop;
            std::unique_ptr<typename loop_type::state>     m_st;
            std::unique_ptr<typename loop_type::workspace> m_ws;
            std::vector<double>                            m_hist; ///< each feed's clipped output, a ring
            std::vector<double>                            m_x;    ///< the hop's near end
            std::vector<S>                                 m_y;    ///< the hop's microphone
            std::vector<S>                                 m_out;  ///< the feeds, interleaved
            std::vector<double>                            m_acc;
            std::vector<std::vector<S>>                    m_fhat;
            std::size_t                                    m_t   = 0;
            long                                           m_blk = 0;
        };


        /// Whether a copy of `loop` howls at `gain_db` over `hops` hops of `material` from `seed`.
        template <typename Loop>
        bool feeds_howls_at(const Loop& loop, double gain_db, howl_material material, std::size_t hops, unsigned seed) {
            Loop                          probe = loop;
            howl_material_stream          v(material, hops * guard_hop, seed);
            std::array<double, guard_hop> x{};
            probe.set_gain_db(gain_db);
            for (std::size_t blk = 0; blk < hops; ++blk) {
                v.next(x.data(), x.size());
                if (probe.step(x.data()) >= 100.0) {
                    return true;
                }
            }
            return false;
        }


        /// The loop's stable gain, bisected between `lo_db` and `hi_db` to `tol_db` on copies of
        /// `loop`. @return the largest gain probed that did not howl.
        template <typename Loop>
        double feeds_stable_gain_db(const Loop& loop, howl_material material, std::size_t hops, unsigned seed,
                                    double lo_db, double hi_db, double tol_db = 0.5) {
            if (feeds_howls_at(loop, lo_db, material, hops, seed)) {
                return lo_db;
            }
            while (hi_db - lo_db > tol_db) {
                const double mid = 0.5 * (lo_db + hi_db);
                if (feeds_howls_at(loop, mid, material, hops, seed)) {
                    hi_db = mid;
                }
                else {
                    lo_db = mid;
                }
            }
            return lo_db;
        }


        /// A room of two paths for the feeds: the pair, their sum, the sum with the second at a
        /// quarter, and the sum's exact limit at S1, which every stable gain is measured over.
        struct feeds_room {
            std::string                      name;
            std::vector<std::vector<double>> paths;
            std::vector<double>              sum;
            std::vector<double>              low_sum;
            double                           open_db = 0.0;
        };

        /// The room pair `name` of guard_runs.h: "cabin" or "mt5+mt9".
        inline feeds_room make_feeds_room(const std::string& name) {
            feeds_room r;
            r.name    = name;
            r.paths   = guard_room_pair(name);
            r.sum     = guard_path_sum(r.paths);
            r.low_sum = r.paths[0];
            for (std::size_t i = 0; i < r.low_sum.size(); ++i) {
                r.low_sum[i] += 0.25 * r.paths[1][i];
            }
            r.open_db = exact_msg_db(r.sum, guard_s1, guard_exact_bins);
            return r;
        }


        /// A scene: its feeds and their shifts. One feed plays the sum of the room's paths, so every
        /// scene's loop hears the same room at unit mix.
        struct feeds_scene {
            const char*           name;
            std::size_t           feeds;
            std::array<double, 2> shift_hz;
        };

        inline constexpr feeds_scene feeds_one{"one feed at +2 Hz", 1, {2.0, 0.0}};
        inline constexpr feeds_scene feeds_equal{"two feeds at +2 Hz", 2, {2.0, 2.0}};
        inline constexpr feeds_scene feeds_apart{"two feeds at +2 and -2 Hz", 2, {2.0, -2.0}};


        /// What a change in the monitor mix did to the feedback the canceller left, each level its
        /// power over the unit near end in dB: over the second before, at its loudest 0.1 s in the
        /// two seconds after, and over the last four of the ten after.
        struct feeds_change {
            double before    = 0.0;
            double peak      = 0.0;
            double after     = 0.0;
            double rise      = 0.0;   ///< the peak over the larger of before and after
            double recover_s = 0.0;   ///< the end of the last 0.1 s more than 3 dB over that larger, to 2 s
            bool   howled    = false; ///< a hop's residual reached RMS 100, the 40 dB rule
        };


        /// What a scene measured: its stable gain over the room's open limit, and the same with the
        /// canceller held at 0, what the shifts give alone; the misalignment of the sum the mix plays
        /// and of each path (one feed's is the sum's); and a mix change each way.
        struct feeds_result {
            double       asg   = 0.0;
            double       dry   = 0.0;
            double       sum   = 0.0;
            double       path0 = 0.0;
            double       path1 = 0.0;
            feeds_change down; ///< the second feed from 1 to 1/4
            feeds_change up;   ///< and back
        };


        /// The scenes' timing: the convergence at the open limit less 3 dB, the stable gain's probes,
        /// and the mix changes at the open limit plus 6 dB, where only the canceller holds the loop.
        inline constexpr double feeds_converge_s = 20.0;
        inline constexpr double feeds_probe_s    = 2.0;
        inline constexpr double feeds_below_db   = -3.0;
        inline constexpr double feeds_above_db   = 6.0;

        /// The material's normalization: two minutes, longer than a scene draws.
        inline constexpr std::size_t feeds_material_frames = 120 * 48000;


        /// The feedback's power over `hops` hops, dB over the unit near end; `howled` set where a hop
        /// passes the 40 dB rule.
        template <typename Loop>
        double feeds_feedback_db(Loop& loop, howl_material_stream& v, std::size_t hops, bool& howled) {
            std::array<double, guard_hop> x{};
            double                        acc = 0.0;
            for (std::size_t blk = 0; blk < hops; ++blk) {
                v.next(x.data(), x.size());
                if (loop.step(x.data()) >= 100.0) {
                    howled = true;
                }
                const double f = loop.feedback_rms();
                acc += f * f;
            }
            return 10.0 * std::log10(acc / static_cast<double>(hops) + 1e-300);
        }


        /// `hops` hops of `v` into `loop`.
        template <typename Loop>
        void feeds_drive(Loop& loop, howl_material_stream& v, std::size_t hops) {
            std::array<double, guard_hop> x{};
            for (std::size_t blk = 0; blk < hops; ++blk) {
                v.next(x.data(), x.size());
                static_cast<void>(loop.step(x.data()));
            }
        }


        /// A copy of `loop` at the gain `gain_db` for two seconds, then `change` applied to it.
        template <typename Loop, typename Change>
        feeds_change feeds_measure_change(Loop loop, howl_material_stream& v, double gain_db, Change change) {
            feeds_change c;
            loop.set_gain_db(gain_db);
            feeds_drive(loop, v, guard_hops_of(1.0));
            c.before = feeds_feedback_db(loop, v, guard_hops_of(1.0), c.howled);
            change(loop);
            std::array<double, 20> early{};
            for (double& w : early) {
                w = feeds_feedback_db(loop, v, guard_hops_of(0.1), c.howled);
            }
            static_cast<void>(feeds_feedback_db(loop, v, guard_hops_of(4.0), c.howled));
            c.after            = feeds_feedback_db(loop, v, guard_hops_of(4.0), c.howled);
            c.peak             = *std::max_element(early.begin(), early.end());
            const double level = std::max(c.before, c.after);
            c.rise             = c.peak - level;
            for (std::size_t t = early.size(); t > 0; --t) {
                if (early[t - 1] > level + 3.0) {
                    c.recover_s = 0.1 * static_cast<double>(t);
                    break;
                }
            }
            return c;
        }


        /// One scene in `room` on `material` at `seed`, the Kalman or the NLMS core; its mix changes
        /// where `changes` holds.
        template <typename Core>
        feeds_result feeds_run(const feeds_room& room, const feeds_scene& scene, howl_material material, unsigned seed,
                               bool changes) {
            feeds_result         res;
            howl_material_stream v(material, feeds_material_frames, seed);
            const double         k    = room.open_db + feeds_below_db;
            const double         k_op = room.open_db + feeds_above_db;
            const auto           asg  = [&](const auto& loop) {
                return feeds_stable_gain_db(loop, material, guard_hops_of(feeds_probe_s), seed + 92, room.open_db - 6.0,
                                                       room.open_db + 40.0)
                       - room.open_db;
            };
            if (scene.feeds == 1) {
                using loop_type = feeds_loop<double, Core, 1>;
                typename loop_type::config cfg;
                cfg.paths                       = {room.sum};
                cfg.gain_db                     = k;
                cfg.mix                         = {1.0};
                cfg.shift_hz                    = {scene.shift_hz[0]};
                typename loop_type::config held = cfg;
                held.adapt                      = false;
                res.dry                         = asg(loop_type(held));
                loop_type loop(cfg);
                feeds_drive(loop, v, guard_hops_of(feeds_converge_s));
                res.sum   = loop.sum_misalignment_db();
                res.path0 = res.sum;
                res.path1 = res.sum;
                res.asg   = asg(loop);
                if (changes) {
                    const std::array<std::vector<double>, 1> low{room.low_sum};
                    const std::array<std::vector<double>, 1> full{room.sum};
                    res.down  = feeds_measure_change(loop, v, k_op, [&](loop_type& l) { l.set_paths(low); });
                    cfg.paths = low;
                    loop_type quiet(cfg);
                    feeds_drive(quiet, v, guard_hops_of(feeds_converge_s));
                    res.up = feeds_measure_change(quiet, v, k_op, [&](loop_type& l) { l.set_paths(full); });
                }
                return res;
            }
            using loop_type = feeds_loop<double, Core, 2>;
            typename loop_type::config cfg;
            cfg.paths                       = {room.paths[0], room.paths[1]};
            cfg.gain_db                     = k;
            cfg.mix                         = {1.0, 1.0};
            cfg.shift_hz                    = scene.shift_hz;
            typename loop_type::config held = cfg;
            held.adapt                      = false;
            res.dry                         = asg(loop_type(held));
            loop_type loop(cfg);
            feeds_drive(loop, v, guard_hops_of(feeds_converge_s));
            res.sum   = loop.sum_misalignment_db();
            res.path0 = loop.misalignment_db(0);
            res.path1 = loop.misalignment_db(1);
            res.asg   = asg(loop);
            if (changes) {
                res.down = feeds_measure_change(loop, v, k_op, [&](loop_type& l) { l.set_mix(k_op, {1.0, 0.25}); });
                cfg.mix  = {1.0, 0.25};
                loop_type quiet(cfg);
                feeds_drive(quiet, v, guard_hops_of(feeds_converge_s));
                res.up = feeds_measure_change(quiet, v, k_op, [&](loop_type& l) { l.set_mix(k_op, {1.0, 1.0}); });
            }
            return res;
        }

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_FEEDS_LOOP_H
