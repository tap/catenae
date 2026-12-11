/// @file guard_runs.h
/// @brief The howl guard's runs on guard_loop.h: a live run from reset with a block-by-block trace
/// of the guard and the oracles, one microphone or two, and the measures taken of a trace.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/support/guard_runs.h at c6ce7a7 (NOTICE.md), so that a row means the
// same measurement as MuTap's. A live run starts from reset, the canceller cold and the guard
// arming, at the operating gain, and records each block: the largest residual RMS (the 40 dB rule),
// microphone 0's mode, verdict, A', D and whether it tripped or re-armed on the timer, and where
// asked the misalignment every 8 blocks. The scene is MuTap's: a walk to another room or a louder
// coupling at a time, the gain stepped, a gap of digital silence in the singer and the track, a
// soundcheck over its first seconds, its thresholds applied or not. Each signal is read as a stream
// (howl_materials.h). MuTap's bisection of the canceller's limit, which only its sweep runs, is not
// carried: the rows take its operating points from its table. Neither are its shadow guards, whose
// margin grid is its sweep's.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_GUARD_RUNS_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_GUARD_RUNS_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "cancellers/guard_loop.h"
#include "cancellers/howl_runs.h"
#include "cancellers/rooms.h"

namespace catenae_test {

    namespace cancellers {

        using guard_mode = catenae::howl_guard_mode;

        /// The name MuTap's rows print for a mode.
        inline const char* guard_mode_name(guard_mode m) {
            switch (m) {
            case guard_mode::arming:
                return "ARMING";
            case guard_mode::open:
                return "OPEN";
            case guard_mode::open_capped:
                return "OPEN_CAPPED";
            case guard_mode::ducked:
                return "DUCKED";
            case guard_mode::releasing:
                return "RELEASING";
            case guard_mode::latched:
                return "LATCHED";
            }
            return "?";
        }


        /// One single-microphone run.
        struct guard_run_spec {
            std::string    room = "cabin";
            std::string    room2;             ///< a walk's destination; empty, none
            double         scale2     = 1.0;  ///< a louder coupling, F to scale2 F, where room2 is empty
            double         t_change_s = -1.0; ///< below 0, no change
            guard_material mat;
            unsigned       seed         = 1;
            std::size_t    round_trip   = guard_s1;
            double         gain_db      = 0.0; ///< K
            double         seconds      = 20.0;
            bool           guarded      = true;
            bool           capped       = false;
            double         cap_db       = 0.0;   ///< relative to K, where capped
            bool           lost_strike  = true;  ///< a verdict lost in probation strikes
            bool           oracle       = false; ///< the misalignment every 8 blocks
            double         t_step_s     = -1.0;  ///< at or above 0, K steps by step_db here
            double         step_db      = 0.0;
            double         gap_from_s   = -1.0;  ///< at or above 0, the singer and the track silent ...
            double         gap_s        = 0.0;   ///< ... this long: a gap between songs
            double         soundcheck_s = -1.0;  ///< at or above 0, a soundcheck over this long from reset
            bool           apply        = false; ///< its thresholds applied
        };


        /// A run's trace, microphone 0's for the guard.
        struct guard_trace {
            std::vector<float>                     e_rms; ///< the largest residual RMS
            std::vector<guard_mode>                mode;
            std::vector<std::uint8_t>              ok;
            std::vector<float>                     a_db;  ///< A', dB
            std::vector<float>                     d_db;  ///< D, dB
            std::vector<std::uint8_t>              trip;  ///< a trip applied this block
            std::vector<std::uint8_t>              rearm; ///< a re-arm on the timer this block
            std::vector<long>                      o_blk; ///< the oracle's blocks
            std::vector<float>                     o_mis; ///< its misalignment there, dB
            long                                   change      = -1;
            std::uint32_t                          strikes     = 0;
            bool                                   latched     = false;
            double                                 level_db    = 0.0; ///< the restore level at the end
            double                                 end_gain_db = 0.0; ///< the gain at the end
            std::uint32_t                          rearms      = 0;
            std::uint32_t                          hints       = 0;
            long                                   unprotected = -1; ///< the first block unprotected
            catenae::howl_guard_soundcheck<double> soundcheck{};
            long                                   soundcheck_block = -1; ///< the block its end followed

            std::size_t size() const {
                return e_rms.size();
            }
        };


        /// A live run's loop: its room, round trip, gains and policy, and the change it makes.
        inline typename guard_loop<double, 1, true>::config guard_config_of(const guard_run_spec& s) {
            typename guard_loop<double, 1, true>::config cfg;
            cfg.paths      = {guard_room(s.room)};
            cfg.round_trip = s.round_trip;
            cfg.gain_db    = s.gain_db;
            cfg.aux_db     = s.mat.aux_db;
            if (s.t_change_s >= 0.0) {
                cfg.change_block = static_cast<long>(guard_blocks_of(s.t_change_s));
                if (!s.room2.empty()) {
                    cfg.paths2 = {guard_room(s.room2)};
                }
                else {
                    cfg.change_scale = s.scale2;
                }
            }
            cfg.policy = guard_policy<double>(s.capped, s.cap_db, s.lost_strike);
            return cfg;
        }


        /// A live run's near ends a block at a time: the singer and the backing track, silent
        /// over the song's gap.
        class guard_feed {
          public:
            guard_feed(const guard_run_spec& s, std::size_t n_blk)
            : m_singer(guard_singer(s.mat, n_blk * guard_block, s.seed))
            , m_track(guard_backing_track(s.seed))
            , m_g0(s.gap_from_s >= 0.0 ? guard_blocks_of(s.gap_from_s) : n_blk)
            , m_g1(s.gap_from_s >= 0.0 ? guard_blocks_of(s.gap_from_s + s.gap_s) : n_blk) {}

            /// Block `blk`'s near ends.
            void read(std::size_t blk) {
                m_singer.next(m_v.data(), guard_block);
                for (double& value : m_a) {
                    value = m_track.next();
                }
                if (blk >= m_g0 && blk < m_g1) {
                    m_v.fill(0.0);
                    m_a.fill(0.0);
                }
            }

            const double* singer() const {
                return m_v.data();
            }

            const double* track() const {
                return m_a.data();
            }

          private:
            howl_material_stream            m_singer;
            cyclic_white_stream             m_track;
            std::size_t                     m_g0;
            std::size_t                     m_g1;
            std::array<double, guard_block> m_v{};
            std::array<double, guard_block> m_a{};
        };


        /// The unguarded twin's run: its residual's RMS a block.
        inline guard_trace guard_twin_run(const guard_run_spec&                               s,
                                          const typename guard_loop<double, 1, true>::config& cfg, long step_blk) {
            using twin1                  = guard_loop<double, 1, false>;
            const std::size_t      n_blk = guard_blocks_of(s.seconds);
            guard_feed             feed(s, n_blk);
            typename twin1::config tc;
            tc.paths        = cfg.paths;
            tc.paths2       = cfg.paths2;
            tc.change_scale = cfg.change_scale;
            tc.change_block = cfg.change_block;
            tc.round_trip   = cfg.round_trip;
            tc.gain_db      = cfg.gain_db;
            tc.aux_db       = cfg.aux_db;
            twin1       loop(tc);
            guard_trace t;
            t.change = cfg.change_block;
            t.e_rms.reserve(n_blk);
            for (std::size_t blk = 0; blk < n_blk; ++blk) {
                feed.read(blk);
                if (static_cast<long>(blk) == step_blk) {
                    loop.set_gain_db(s.gain_db + s.step_db);
                }
                const double* x[1] = {feed.singer()};
                t.e_rms.push_back(static_cast<float>(loop.step(x, s.mat.aux ? feed.track() : nullptr)));
            }
            return t;
        }


        /// Block `blk`'s guard reading into the trace.
        template <typename Reading>
        void guard_record(guard_trace& t, const Reading& g, std::size_t blk, std::uint32_t& rearms) {
            if (t.unprotected < 0 && g.unprotected) {
                t.unprotected = static_cast<long>(blk);
            }
            t.mode.push_back(g.mode);
            t.ok.push_back(g.ok ? 1 : 0);
            t.a_db.push_back(static_cast<float>(10.0 * std::log10(g.uncertainty)));
            t.d_db.push_back(static_cast<float>(10.0 * std::log10(g.shadow)));
            t.trip.push_back(g.tripped ? 1 : 0);
            t.rearm.push_back(g.rearms > rearms ? 1 : 0);
            rearms = g.rearms;
        }


        /// A live run from reset (the file's comment).
        inline guard_trace guard_live_run(const guard_run_spec& s) {
            using loop1                = guard_loop<double, 1, true>;
            const std::size_t n_blk    = guard_blocks_of(s.seconds);
            const auto        cfg      = guard_config_of(s);
            const long        step_blk = s.t_step_s >= 0.0 ? static_cast<long>(guard_blocks_of(s.t_step_s)) : -1L;
            const long sc_blk = s.soundcheck_s >= 0.0 ? static_cast<long>(guard_blocks_of(s.soundcheck_s)) - 1 : -1L;
            if (!s.guarded) {
                return guard_twin_run(s, cfg, step_blk);
            }
            guard_feed  feed(s, n_blk);
            loop1       loop(cfg);
            guard_trace t;
            t.change = cfg.change_block;
            t.e_rms.reserve(n_blk);
            t.mode.reserve(n_blk);
            t.ok.reserve(n_blk);
            t.a_db.reserve(n_blk);
            t.d_db.reserve(n_blk);
            t.trip.reserve(n_blk);
            t.rearm.reserve(n_blk);
            if (sc_blk >= 0) {
                loop.begin_soundcheck();
            }
            std::uint32_t rearms = 0;
            for (std::size_t blk = 0; blk < n_blk; ++blk) {
                feed.read(blk);
                if (static_cast<long>(blk) == step_blk) {
                    loop.set_gain_db(s.gain_db + s.step_db);
                }
                const double* x[1] = {feed.singer()};
                t.e_rms.push_back(static_cast<float>(loop.step(x, s.mat.aux ? feed.track() : nullptr)));
                if (static_cast<long>(blk) == sc_blk) {
                    loop.end_soundcheck(s.apply);
                    t.soundcheck       = loop.reading().microphones[0].guard.soundcheck;
                    t.soundcheck_block = sc_blk;
                }
                guard_record(t, loop.reading().microphones[0].guard, blk, rearms);
                if (s.oracle && blk % guard_oracle_every == 0) {
                    t.o_blk.push_back(static_cast<long>(blk));
                    t.o_mis.push_back(static_cast<float>(loop.misalignment_db(0)));
                }
            }
            const auto g  = loop.reading().microphones[0].guard;
            t.strikes     = g.strikes;
            t.latched     = g.latched;
            t.level_db    = g.level_db;
            t.end_gain_db = g.gain_db;
            t.rearms      = g.rearms;
            t.hints       = g.hints;
            return t;
        }


        // ------------------------------------------------------------------------------ two mics

        /// The two-microphone near ends: two singers a fifth apart (300 and 200 Hz), each heard by
        /// the other's microphone through a leakage path 10 dB down, as a stream. MuTap's
        /// two_mic_loop.h's separated singers, its leakage path and `near_end_at`, the same values.
        class two_mic_near_ends {
          public:
            two_mic_near_ends(std::size_t n, unsigned seed, double leak_db = -10.0)
            : m_n(n)
            , m_seed(seed) {
                m_h[0] = leakage_path(0);
                m_h[1] = leakage_path(1);
                restart();
                std::array<double, 2> e_own  = {0.0, 0.0};
                std::array<double, 2> e_leak = {0.0, 0.0};
                for (std::size_t i = 0; i < n; ++i) {
                    std::array<double, 2> own{};
                    std::array<double, 2> leak{};
                    frame(own, leak);
                    for (std::size_t m = 0; m < 2; ++m) {
                        e_own[m] += own[m] * own[m];
                        e_leak[m] += leak[m] * leak[m];
                    }
                }
                for (std::size_t m = 0; m < 2; ++m) {
                    m_gain[m] = std::pow(10.0, leak_db / 20.0) * std::sqrt(e_own[m] / e_leak[m]);
                }
                restart();
            }

            /// The next `frames` frames of each microphone's near end.
            void next(double* x0, double* x1, std::size_t frames) {
                for (std::size_t f = 0; f < frames; ++f) {
                    std::array<double, 2> own{};
                    std::array<double, 2> leak{};
                    frame(own, leak);
                    x0[f] = own[0] + m_gain[0] * leak[0];
                    x1[f] = own[1] + m_gain[1] * leak[1];
                }
            }

          private:
            static constexpr std::size_t ring = 512;

            /// The leakage path from the other singer to microphone m: a direct arrival at 96 or
            /// 144 frames and a 256-tap decaying tail 6 dB below it, unit energy.
            static std::vector<double> leakage_path(std::size_t mic) {
                const std::size_t   delay      = (mic == 0) ? 96 : 144;
                const auto          tail       = random_decaying_rir<double>(256, 500U + static_cast<unsigned>(mic));
                const double        tail_scale = std::pow(10.0, -6.0 / 20.0);
                std::vector<double> h(delay, 0.0);
                h.push_back(1.0);
                for (const double v : tail) {
                    h.push_back(tail_scale * v);
                }
                double energy = 0.0;
                for (const double v : h) {
                    energy += v * v;
                }
                for (double& v : h) {
                    v /= std::sqrt(energy);
                }
                return h;
            }

            void restart() {
                m_own[0] = std::make_unique<howl_material_stream>(howl_material::voiced, m_n, m_seed, std::size_t{160});
                m_own[1] = std::make_unique<howl_material_stream>(howl_material::voiced, m_n, m_seed + 1000U,
                                                                  std::size_t{240});
                m_hist[0].fill(0.0);
                m_hist[1].fill(0.0);
                m_i = 0;
            }

            /// Each singer's next frame, and what each microphone hears of the other.
            void frame(std::array<double, 2>& own, std::array<double, 2>& leak) {
                m_own[0]->next(&own[0], 1);
                m_own[1]->next(&own[1], 1);
                m_hist[0][m_i % ring] = own[0];
                m_hist[1][m_i % ring] = own[1];
                for (std::size_t m = 0; m < 2; ++m) {
                    const std::array<double, ring>& other = m_hist[1 - m];
                    const std::vector<double>&      h     = m_h[m];
                    double                          acc   = 0.0;
                    for (std::size_t k = 0; k < h.size() && k <= m_i; ++k) {
                        acc += h[k] * other[(m_i - k) % ring];
                    }
                    leak[m] = acc;
                }
                ++m_i;
            }

            std::size_t                                          m_n;
            unsigned                                             m_seed;
            std::array<std::vector<double>, 2>                   m_h;
            std::array<std::unique_ptr<howl_material_stream>, 2> m_own;
            std::array<std::array<double, ring>, 2>              m_hist{};
            std::array<double, 2>                                m_gain = {0.0, 0.0};
            std::size_t                                          m_i    = 0;
        };


        /// MuTap's room pairs: "cabin", the cabin's fixture at taps [0, 1024) and [256, 1280); or
        /// "mtA+mtB", synthetic rooms A and B.
        inline std::vector<std::vector<double>> guard_room_pair(const std::string& name) {
            const std::size_t plus = name.find('+');
            if (plus != std::string::npos) {
                return {guard_room(name.substr(0, plus)), guard_room(name.substr(plus + 1))};
            }
            if (name == "cabin") {
                return {guard_fixture_window(rooms::cabin, 0), guard_fixture_window(rooms::cabin, 256)};
            }
            ADD_FAILURE() << "no room pair " << name;
            return {};
        }


        /// The sum of a pair's paths, whose open limit is the pair's.
        inline std::vector<double> guard_path_sum(const std::vector<std::vector<double>>& paths) {
            std::vector<double> s(paths.front().size(), 0.0);
            for (const std::vector<double>& p : paths) {
                for (std::size_t i = 0; i < s.size(); ++i) {
                    s[i] += p[i];
                }
            }
            return s;
        }


        /// One two-microphone run: from reset at `gain_db`, microphone 1's path scaled by
        /// `force_scale` at `t_force_s`, a howl at one microphone.
        struct guard_two_mic_spec {
            std::string pair        = "cabin";
            bool        aux         = false;
            unsigned    seed        = 1;
            double      gain_db     = 0.0;
            double      t_force_s   = 10.0;
            double      force_scale = 4.0;
            double      seconds     = 20.0;
            bool        capped      = false;
            double      cap_db      = 0.0;
        };


        /// A two-microphone run's trace.
        struct guard_two_mic_trace {
            std::vector<float>                       e_rms; ///< the largest residual RMS
            std::array<std::vector<guard_mode>, 2>   mode;
            std::array<std::vector<std::uint8_t>, 2> trip;
            long                                     force     = 0;
            std::uint32_t                            fallbacks = 0;

            std::size_t size() const {
                return e_rms.size();
            }
        };


        /// A two-microphone live run from reset.
        inline guard_two_mic_trace guard_two_mic_run(const guard_two_mic_spec& s) {
            using loop2                  = guard_loop<double, 2, true>;
            const std::size_t      n_blk = guard_blocks_of(s.seconds);
            two_mic_near_ends      ends(n_blk * guard_block, s.seed);
            cyclic_white_stream    track = guard_backing_track(s.seed);
            typename loop2::config cfg;
            cfg.paths        = guard_room_pair(s.pair);
            cfg.paths2       = cfg.paths;
            cfg.change_block = static_cast<long>(guard_blocks_of(s.t_force_s));
            for (double& f : cfg.paths2[1]) {
                f *= s.force_scale;
            }
            cfg.gain_db = s.gain_db;
            cfg.policy  = guard_policy<double>(s.capped, s.cap_db);
            loop2               loop(cfg);
            guard_two_mic_trace t;
            t.force = cfg.change_block;
            std::array<double, guard_block> v0{};
            std::array<double, guard_block> v1{};
            std::array<double, guard_block> a{};
            const double*                   x[2] = {v0.data(), v1.data()};
            for (std::size_t blk = 0; blk < n_blk; ++blk) {
                ends.next(v0.data(), v1.data(), guard_block);
                for (double& value : a) {
                    value = track.next();
                }
                t.e_rms.push_back(static_cast<float>(loop.step(x, s.aux ? a.data() : nullptr)));
                const auto r = loop.reading();
                for (std::size_t m = 0; m < 2; ++m) {
                    t.mode[m].push_back(r.microphones[m].guard.mode);
                    t.trip[m].push_back(r.microphones[m].guard.tripped ? 1 : 0);
                }
            }
            t.fallbacks = loop.reading().fallbacks;
            return t;
        }


        // ------------------------------------------------------------------------------ measures

        /// Blocks to seconds.
        inline double guard_secs(long blocks) {
            return static_cast<double>(blocks) * guard_block_s();
        }


        /// The first block at or after `from` in mode m; -1, none.
        inline long first_mode(const guard_trace& t, guard_mode m, long from = 0) {
            for (std::size_t i = static_cast<std::size_t>(std::max(from, 0L)); i < t.mode.size(); ++i) {
                if (t.mode[i] == m) {
                    return static_cast<long>(i);
                }
            }
            return -1;
        }


        /// Blocks in mode m over [from, to).
        inline std::size_t blocks_in(const guard_trace& t, guard_mode m, std::size_t from = 0,
                                     std::size_t to = static_cast<std::size_t>(-1)) {
            const std::size_t end = std::min(to, t.mode.size());
            std::size_t       n   = 0;
            for (std::size_t i = std::min(from, end); i < end; ++i) {
                n += t.mode[i] == m ? 1U : 0U;
            }
            return n;
        }


        /// Entries into mode m over [from, to): blocks in m whose predecessor is not.
        inline std::size_t entries(const guard_trace& t, guard_mode m, std::size_t from = 0,
                                   std::size_t to = static_cast<std::size_t>(-1)) {
            const std::size_t end = std::min(to, t.mode.size());
            std::size_t       n   = 0;
            for (std::size_t i = std::min(std::max<std::size_t>(from, 1), end); i < end; ++i) {
                n += (t.mode[i] == m && t.mode[i - 1] != m) ? 1U : 0U;
            }
            return n;
        }


        /// Blocks at the 40 dB rule over [from, to).
        inline std::size_t howl_blocks(const std::vector<float>& e_rms, std::size_t from = 0,
                                       std::size_t to = static_cast<std::size_t>(-1)) {
            const std::size_t end = std::min(to, e_rms.size());
            std::size_t       n   = 0;
            for (std::size_t i = std::min(from, end); i < end; ++i) {
                n += e_rms[i] >= 100.0F ? 1U : 0U;
            }
            return n;
        }


        /// The longest run of blocks at the 40 dB rule from `from`, seconds.
        inline double longest_howl_s(const std::vector<float>& e_rms, std::size_t from = 0) {
            std::size_t best = 0;
            std::size_t cur  = 0;
            for (std::size_t i = std::min(from, e_rms.size()); i < e_rms.size(); ++i) {
                cur  = e_rms[i] >= 100.0F ? cur + 1 : 0;
                best = std::max(best, cur);
            }
            return guard_secs(static_cast<long>(best));
        }


        /// The misalignment oracle after a change at block c: a mismatch where the misalignment is
        /// over its median across the 2 s before c by 3 dB; the first block after c that starts 0.3
        /// s back under it; -1, never; -2, the change never seen.
        inline long reconverged(const guard_trace& t, long c) {
            std::vector<double> base;
            for (std::size_t k = 0; k < t.o_blk.size(); ++k) {
                if (t.o_blk[k] >= c - static_cast<long>(guard_blocks_of(2.0)) && t.o_blk[k] < c) {
                    base.push_back(static_cast<double>(t.o_mis[k]));
                }
            }
            if (base.empty()) {
                return -1;
            }
            std::sort(base.begin(), base.end()); // the upper median, rooms.h's, in place
            const double thr      = base[base.size() / 2] + 3.0;
            const auto   debounce = static_cast<long>(guard_blocks_of(0.3));
            bool         seen     = false;
            long         start    = -1;
            for (std::size_t k = 0; k < t.o_blk.size(); ++k) {
                if (t.o_blk[k] < c) {
                    continue;
                }
                if (static_cast<double>(t.o_mis[k]) > thr) {
                    seen  = true;
                    start = -1;
                }
                else if (seen) {
                    if (start < 0) {
                        start = t.o_blk[k];
                    }
                    if (t.o_blk[k] - start >= debounce) {
                        return start;
                    }
                }
            }
            return seen ? -1 : -2;
        }

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_GUARD_RUNS_H
