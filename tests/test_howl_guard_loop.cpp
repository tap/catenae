/// @file test_howl_guard_loop.cpp
/// @brief The howl guard in a closed loop: a guarded canceller behind the speech cascade, closed
/// around the battery's rooms, in MuTap's guard scenes.
//
// Copyright 2026 Timothy Place
//
// MuTap's tests/test_howl_guard_host.cpp at c6ce7a7 (NOTICE.md), its rows from the cold starts to
// the soundcheck: each test's name and scene are MuTap's, run by guard_runs.h, and its comment gives
// MuTap's measured figure beside catenae's, which the test prints as "[ guard loop ]" lines. Built
// with CATENAE_TEST_CLAIMS, in `catenae_tests_feedback_claims`, a claim runs MuTap's row whole, its
// rooms and seed sets, and gates as MuTap's row does; built without it, in `catenae_tests_feedback`,
// each is its canary, one room and one seed, cut short after what it gates, a long check. Under QEMU
// the guarded loop takes about 10 s a second of audio on the M55, so the M55 runs one canary, the
// cold start's, and the hosts the rest.
//
// The loop period is the design's delay and hop, 448 frames where MuTap's is 480 (guard_loop.h),
// so the detector's growth tick is 7 % shorter; no decision a row gates moved with it.
//
// A shifted row's forward path is the gain's mix and the library's frequency_shifter, where MuTap's
// is its harness's shifter; at 0 Hz the shifter is a copy, so the unshifted rows run as they did.
//
// Not here: BusStageCutsTheReverbRing is test_reverb_plate.cpp's BusGainCutsTheReverbRing;
// CostPerBlock is timing, which the ratchet measures; MuTap's sweeps (HowlGuardSweep.*) are not
// built.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/guard_runs.h"

#if CATENAE_TEST_CANCELLER_CLAIMS || CATENAE_TEST_CANCELLER_LONG // the claims, or the canaries: long checks

#if CATENAE_TEST_CANCELLER_CLAIMS || !defined(CATENAE_TEST_EMULATED)
#define CATENAE_TEST_GUARD_LOOP_HOSTED 1
#else
#define CATENAE_TEST_GUARD_LOOP_HOSTED 0
#endif

namespace {

    namespace cn = catenae_test::cancellers;
    using cn::guard_mode;

    constexpr double k_nan = std::numeric_limits<double>::quiet_NaN();


    inline double max_of(const std::vector<double>& v) {
        return v.empty() ? k_nan : *std::max_element(v.begin(), v.end());
    }


    inline double min_of(const std::vector<double>& v) {
        return v.empty() ? k_nan : *std::min_element(v.begin(), v.end());
    }


    /// The upper median, MuTap's; not a number for none.
    inline double med(const std::vector<double>& v) {
        return v.empty() ? k_nan : cn::median(v);
    }


    inline double secs(long hops) {
        return cn::guard_secs(hops);
    }


    inline unsigned count(std::size_t n) {
        return static_cast<unsigned>(n);
    }


    // ------------------------------------------------------------------------------ materials

    constexpr cn::guard_material k_v{cn::howl_material::voiced, true, -12.0};  ///< V: voiced and the track
    constexpr cn::guard_material k_h{cn::howl_material::voiced, false, -12.0}; ///< H: the held note alone


    // ------------------------------------------------------------------------------ operating points

    /// The converged canceller's runaway limit over the exact limit at the 10 ms round trip, dB:
    /// MuTap's table, the median over its five seed sets that its sweep bisects. A protection row
    /// runs at the limit - 6 dB.
    struct op_row {
        const char* room;
        const char* material;
        double      limit_db;
    };

    constexpr op_row k_ops[] = {
        {"cabin", "voiced+aux", 11.89},    {"cabin", "voiced", 9.26},      {"cabin", "music", 10.14},
        {"cabin", "music+aux", 9.96},      {"cabin", "speech", 19.63},     {"cabin", "speech+aux", 19.45},
        {"mt5", "voiced+aux", 11.02},      {"mt5", "voiced", 11.02},       {"mt5", "music", 11.19},
        {"mt5", "music+aux", 11.89},       {"mt5", "speech", 22.62},       {"mt5", "speech+aux", 21.56},
        {"studio", "voiced+aux", 9.08},    {"studio", "voiced", 10.84},    {"studio", "music", 10.84},
        {"studio", "music+aux", 11.02},    {"studio", "speech", 19.28},    {"studio", "speech+aux", 18.93},
        {"rehearsal", "voiced+aux", 9.61}, {"rehearsal", "voiced", 10.66}, {"rehearsal", "music", 12.07},
        {"rehearsal", "music+aux", 11.54}, {"rehearsal", "speech", 15.06}, {"rehearsal", "speech+aux", 13.83},
        {"hall", "voiced+aux", 9.26},      {"hall", "voiced", 7.32},       {"hall", "music", 11.89},
        {"hall", "music+aux", 11.37},      {"hall", "speech", 19.63},      {"hall", "speech+aux", 19.98},
        {"mt9", "voiced+aux", 8.73},       {"mt9", "voiced", 10.31},       {"mt9", "music", 11.19},
        {"mt9", "music+aux", 11.02},       {"mt9", "speech", 21.39},       {"mt9", "speech+aux", 20.51},
    };


    /// The same at the 20 ms round trip, S3: MuTap's table's second column, for the two rooms its rows
    /// run there.
    constexpr op_row k_ops_s3[] = {
        {"cabin", "voiced+aux", 13.12}, {"cabin", "voiced", 14.88}, {"cabin", "music", 15.76},
        {"cabin", "music+aux", 13.48},  {"cabin", "speech", 20.16}, {"cabin", "speech+aux", 19.98},
        {"mt5", "voiced+aux", 12.42},   {"mt5", "voiced", 15.76},   {"mt5", "music", 16.99},
        {"mt5", "music+aux", 16.11},    {"mt5", "speech", 22.62},   {"mt5", "speech+aux", 22.62},
    };


    inline double limit_db(const std::string& room, const cn::guard_material& m,
                           std::size_t round_trip = cn::guard_s1) {
        const std::string name = cn::guard_material_name(m);
        if (round_trip == cn::guard_s1) {
            for (const op_row& r : k_ops) {
                if (room == r.room && name == r.material) {
                    return r.limit_db;
                }
            }
        }
        else {
            for (const op_row& r : k_ops_s3) {
                if (room == r.room && name == r.material) {
                    return r.limit_db;
                }
            }
        }
        ADD_FAILURE() << "no operating point for " << room << ", " << name << " at " << round_trip;
        return k_nan;
    }


    inline double exact_db(const std::string& room, std::size_t round_trip = cn::guard_s1) {
        return cn::guard_exact_db(room, round_trip);
    }


    /// A run from reset in `room` at K = `gain_db`, capped as the protocol caps it, at the exact
    /// limit - 6 dB, where `cap`, its round trip `round_trip`.
    inline cn::guard_run_spec run_at(const std::string& room, const cn::guard_material& m, unsigned seed,
                                     double gain_db, double seconds, bool cap = true,
                                     std::size_t round_trip = cn::guard_s1) {
        cn::guard_run_spec s;
        s.room       = room;
        s.mat        = m;
        s.seed       = seed;
        s.round_trip = round_trip;
        s.gain_db    = gain_db;
        s.seconds    = seconds;
        s.capped     = cap;
        s.cap_db     = (exact_db(room, round_trip) - 6.0) - gain_db;
        return s;
    }


    /// A run at the operating point, the limit - 6 dB.
    inline cn::guard_run_spec operating(const std::string& room, const cn::guard_material& m, unsigned seed,
                                        double seconds) {
        return run_at(room, m, seed, exact_db(room) + limit_db(room, m) - 6.0, seconds);
    }


    // ------------------------------------------------------------------------------ cold starts

    /// MuTap's cold start record over a row's runs.
    struct cold_stats {
        std::string         label;
        std::size_t         runs = 0;
        std::vector<double> t_open;             ///< declared runs: the first OPEN, s
        std::size_t         never  = 0;         ///< runs that never left ARMING
        std::size_t         capped = 0;         ///< runs that reached OPEN_CAPPED
        std::vector<double> t_capped;           ///< ... its first hop, s
        std::vector<double> t_unprot;           ///< the first hop unprotected, s
        std::size_t         ducks          = 0; ///< DUCKED entries
        std::size_t         duck_runs      = 0;
        std::size_t         off_burst      = 0; ///< ... not within 0.5 s of a hop at +20 dB
        std::size_t         off_runs       = 0;
        std::size_t         howl           = 0; ///< hops at the 40 dB rule
        std::size_t         howl_runs      = 0;
        std::size_t         twin_runs      = 0; ///< the unguarded twins
        std::size_t         twin_howl      = 0;
        std::size_t         twin_howl_runs = 0;

        void add(const cn::guard_trace& t) {
            ++runs;
            const long open = cn::first_mode(t, guard_mode::open);
            if (open >= 0) {
                t_open.push_back(secs(open));
            }
            never += cn::hops_in(t, guard_mode::arming) == t.size() ? 1U : 0U;
            const long cap = cn::first_mode(t, guard_mode::open_capped);
            if (cap >= 0) {
                ++capped;
                t_capped.push_back(secs(cap));
            }
            if (t.unprotected >= 0) {
                t_unprot.push_back(secs(t.unprotected));
            }
            const std::size_t d = cn::entries(t, guard_mode::ducked);
            ducks += d;
            duck_runs += d > 0 ? 1U : 0U;
            const std::vector<char> burst = cn::burst_oracle(t.e_rms);
            std::size_t             off   = 0;
            for (std::size_t i = 1; i < t.size(); ++i) {
                const bool entry = t.mode[i] == guard_mode::ducked && t.mode[i - 1] != guard_mode::ducked;
                off += (entry && burst[i] == 0) ? 1U : 0U;
            }
            off_burst += off;
            off_runs += off > 0 ? 1U : 0U;
            const std::size_t h = cn::howl_hops(t.e_rms);
            howl += h;
            howl_runs += h > 0 ? 1U : 0U;
        }

        void add_twin(const cn::guard_trace& t) {
            ++twin_runs;
            const std::size_t h = cn::howl_hops(t.e_rms);
            twin_howl += h;
            twin_howl_runs += h > 0 ? 1U : 0U;
        }

        /// Printed with %u: the M55's C library, which runs this row, has no %zu.
        void print() const {
            std::printf("[ guard loop ] %s, %u runs: declared %u (OPEN median %.2f s, max %.2f); never left ARMING "
                        "%u; capped %u (median %.2f s, min %.2f); unprotected from %.2f s; ducks %u in %u runs, %u "
                        "off a burst in %u; howl %u hops in %u runs; twins %u hops in %u of %u\n",
                        label.c_str(), count(runs), count(t_open.size()), med(t_open), max_of(t_open), count(never),
                        count(capped), med(t_capped), min_of(t_capped), med(t_unprot), count(ducks), count(duck_runs),
                        count(off_burst), count(off_runs), count(howl), count(howl_runs), count(twin_howl),
                        count(twin_howl_runs), count(twin_runs));
        }
    };


    /// A cold start row's scene: its rooms, materials and seeds, at `rel` over the exact limit or,
    /// where that is not a number, `over_limit` over the canceller's limit.
    struct cold_spec {
        std::vector<std::string>        rooms;
        std::vector<cn::guard_material> mats;
        std::vector<unsigned>           seeds;
        double                          rel          = k_nan;
        double                          over_limit   = -6.0;
        double                          seconds      = 20.0;
        double                          twin_seconds = 20.0;
        std::vector<std::string>        twins; ///< the materials also run unguarded
        bool                            cap        = true;
        std::size_t                     round_trip = cn::guard_s1;
        double                          shift_hz   = 0.0; ///< the forward path's shift
    };


    inline std::vector<cold_stats> cold_rows(const cold_spec& c) {
        std::vector<cold_stats> out(c.mats.size());
        for (std::size_t mi = 0; mi < c.mats.size(); ++mi) {
            const std::string name = cn::guard_material_name(c.mats[mi]);
            out[mi].label =
                name + (std::isnan(c.rel) ? std::string(" at the limit ") : std::string(" at the exact limit "))
                + std::to_string(static_cast<int>(std::isnan(c.rel) ? c.over_limit : c.rel)) + " dB"
                + (c.round_trip == cn::guard_s1 ? std::string() : std::string(", S3"))
                + (c.shift_hz > 0.0 ? ", " + std::to_string(static_cast<int>(c.shift_hz)) + " Hz" : std::string());
            for (const std::string& room : c.rooms) {
                for (const unsigned seed : c.seeds) {
                    const double ex = exact_db(room, c.round_trip);
                    const double k =
                        std::isnan(c.rel) ? ex + limit_db(room, c.mats[mi], c.round_trip) + c.over_limit : ex + c.rel;
                    cn::guard_run_spec s = run_at(room, c.mats[mi], seed, k, c.seconds, c.cap, c.round_trip);
                    s.shift_hz           = c.shift_hz;
                    out[mi].add(cn::guard_live_run(s));
                    if (std::find(c.twins.begin(), c.twins.end(), name) != c.twins.end()) {
                        cn::guard_run_spec u = s;
                        u.guarded            = false;
                        u.seconds            = c.twin_seconds;
                        out[mi].add_twin(cn::guard_live_run(u));
                    }
                }
            }
        }
        return out;
    }


#if CATENAE_TEST_GUARD_LOOP_HOSTED

    // ------------------------------------------------------------------------------ walks

    /// MuTap's walk record: a change of room (or of the coupling) at hop `change`.
    struct walk_stats {
        std::string         label;
        std::size_t         runs    = 0;
        std::size_t         ducked  = 0;      ///< runs with a DUCKED after the change
        std::size_t         by_lost = 0;      ///< ... whose first duck was the lost verdict's
        std::vector<double> duck_s;           ///< the first duck after the change, s
        std::vector<double> delta_s;          ///< the first release after it - the reconvergence, s
        std::size_t         early        = 0; ///< first releases before the oracle reconverged
        std::size_t         releases     = 0; ///< every release after the change
        std::size_t         early_all    = 0; ///< ... before the oracle reconverged
        std::size_t         never_reconv = 0;
        std::size_t         howl_post    = 0; ///< howl hops after the change
        std::size_t         howl_pre     = 0; ///< ... before it, counted for the twins
        std::vector<double> longest_s;
        std::size_t         strikes = 0;
        std::size_t         latched = 0;
        std::vector<double> d_pre; ///< D's median over the 2 s before the change, dB

        void add(const cn::guard_trace& t) {
            ++runs;
            const long        c    = t.change;
            const auto        uc   = static_cast<std::size_t>(c);
            const std::size_t from = uc - cn::guard_hops_of(2.0);
            d_pre.push_back(med(std::vector<double>(t.d_db.begin() + static_cast<std::ptrdiff_t>(from),
                                                    t.d_db.begin() + static_cast<std::ptrdiff_t>(uc))));
            const long reconv = cn::reconverged(t, c);
            never_reconv += reconv < 0 ? 1U : 0U;
            const long duck = cn::first_mode(t, guard_mode::ducked, c);
            if (duck >= 0) {
                ++ducked;
                by_lost += t.trip[static_cast<std::size_t>(duck)] == 0 ? 1U : 0U;
                duck_s.push_back(secs(duck - c));
                const long rel = cn::first_mode(t, guard_mode::releasing, duck);
                if (rel >= 0) {
                    if (reconv >= 0) {
                        delta_s.push_back(secs(rel - reconv));
                    }
                    early += (reconv < 0 || rel < reconv) ? 1U : 0U;
                }
            }
            for (std::size_t i = uc + 1; i < t.size(); ++i) {
                if (t.mode[i] == guard_mode::releasing && t.mode[i - 1] != guard_mode::releasing) {
                    ++releases;
                    early_all += (reconv < 0 || static_cast<long>(i) < reconv) ? 1U : 0U;
                }
            }
            howl_post += cn::howl_hops(t.e_rms, uc);
            longest_s.push_back(cn::longest_howl_s(t.e_rms, uc));
            strikes += t.strikes;
            latched += t.latched ? 1U : 0U;
        }

        void add_twin(const cn::guard_trace& t) {
            ++runs;
            howl_pre += cn::howl_hops(t.e_rms, 0, static_cast<std::size_t>(t.change));
            howl_post += cn::howl_hops(t.e_rms, static_cast<std::size_t>(t.change));
            longest_s.push_back(cn::longest_howl_s(t.e_rms, static_cast<std::size_t>(t.change)));
        }

#if CATENAE_TEST_CANCELLER_CLAIMS
        void merge(const walk_stats& o) {
            runs += o.runs;
            ducked += o.ducked;
            by_lost += o.by_lost;
            duck_s.insert(duck_s.end(), o.duck_s.begin(), o.duck_s.end());
            delta_s.insert(delta_s.end(), o.delta_s.begin(), o.delta_s.end());
            early += o.early;
            releases += o.releases;
            early_all += o.early_all;
            never_reconv += o.never_reconv;
            howl_post += o.howl_post;
            howl_pre += o.howl_pre;
            longest_s.insert(longest_s.end(), o.longest_s.begin(), o.longest_s.end());
            strikes += o.strikes;
            latched += o.latched;
            d_pre.insert(d_pre.end(), o.d_pre.begin(), o.d_pre.end());
        }
#endif

        void print() const {
            std::printf("[ guard loop ] %s, %zu runs: ducked %zu (%zu lost, %.2f s after the change); release - "
                        "reconvergence median %.2f s, min %.2f; early %zu, releases %zu (%zu early), never "
                        "reconverged %zu; howl after the change %zu hops, longest %.2f s, before it %zu; strikes "
                        "%zu, latched %zu; D before the change %+.2f dB\n",
                        label.c_str(), runs, ducked, by_lost, med(duck_s), med(delta_s), min_of(delta_s), early,
                        releases, early_all, never_reconv, howl_post, max_of(longest_s), howl_pre, strikes, latched,
                        med(d_pre));
        }
    };


    /// A walk from one room to another.
    struct walk {
        const char* from;
        const char* to;
    };


    /// A walk row's scene: the walk at 10 s, voiced and the track, at `rel` over the exact limit or,
    /// where that is not a number, at the operating point.
    struct walk_spec {
        double seconds      = 25.0;
        double twin_seconds = 25.0;
        bool   twin         = false;
        double rel          = k_nan;
    };


    /// Rows of walks over seeds; the unguarded twins into `unguarded` where asked.
    inline std::vector<walk_stats> walk_rows(const std::vector<walk>& walks, const std::vector<unsigned>& seeds,
                                             const walk_spec& w, std::vector<walk_stats>* unguarded = nullptr) {
        std::vector<walk_stats> out(walks.size());
        std::vector<walk_stats> ug(walks.size());
        for (std::size_t r = 0; r < walks.size(); ++r) {
            out[r].label = std::string(walks[r].from) + " -> " + walks[r].to;
            ug[r].label  = out[r].label + ", unguarded";
            for (const unsigned seed : seeds) {
                const double       ex = exact_db(walks[r].from);
                cn::guard_run_spec s  = std::isnan(w.rel) ? operating(walks[r].from, k_v, seed, w.seconds)
                                                          : run_at(walks[r].from, k_v, seed, ex + w.rel, w.seconds);
                s.room2               = walks[r].to;
                s.t_change_s          = 10.0;
                s.oracle              = true;
                out[r].add(cn::guard_live_run(s));
                if (w.twin) {
                    cn::guard_run_spec u = s;
                    u.guarded            = false;
                    u.seconds            = w.twin_seconds;
                    ug[r].add_twin(cn::guard_live_run(u));
                }
            }
        }
        if (unguarded != nullptr) {
            *unguarded = std::move(ug);
        }
        return out;
    }


    // ------------------------------------------------------------------------------ louder coupling

    /// MuTap's re-arm record after F becomes 2 F.
    struct rearm_stats {
        std::string         label;
        std::size_t         runs   = 0;
        std::size_t         ducked = 0;
        std::vector<double> duck_s; ///< the first duck - the change, s
        std::size_t         rearmed = 0;
        std::vector<double> rearm_s;        ///< the first re-arm - the first duck, s
        std::size_t         pumps      = 0; ///< lost ducks after the first re-arm
        std::size_t         lost_ducks = 0; ///< lost ducks after the change
        std::size_t         trip_ducks = 0;
        std::size_t         howl_after = 0; ///< howl hops after the change
        std::size_t         rehowl     = 0; ///< ... after the first re-arm
        std::size_t         strikes    = 0;
        std::size_t         latched    = 0;
        std::vector<double> level_db; ///< the restore level at the end, dB

        void add(const cn::guard_trace& t) {
            ++runs;
            strikes += t.strikes;
            latched += t.latched ? 1U : 0U;
            level_db.push_back(t.level_db);
            const auto c    = static_cast<std::size_t>(t.change);
            const long duck = cn::first_mode(t, guard_mode::ducked, t.change);
            if (duck >= 0) {
                ++ducked;
                duck_s.push_back(secs(duck - t.change));
            }
            long first_rearm = -1;
            for (std::size_t i = c; i < t.size() && first_rearm < 0; ++i) {
                first_rearm = t.rearm[i] != 0 ? static_cast<long>(i) : -1;
            }
            for (std::size_t i = c; i < t.size(); ++i) {
                const bool entry = t.mode[i] == guard_mode::ducked && t.mode[i - 1] != guard_mode::ducked;
                trip_ducks += (entry && t.trip[i] != 0) ? 1U : 0U;
                lost_ducks += (entry && t.trip[i] == 0) ? 1U : 0U;
                pumps += (entry && t.trip[i] == 0 && first_rearm >= 0 && static_cast<long>(i) > first_rearm) ? 1U : 0U;
            }
            howl_after += cn::howl_hops(t.e_rms, c);
            if (first_rearm >= 0) {
                ++rearmed;
                if (duck >= 0) {
                    rearm_s.push_back(secs(first_rearm - duck));
                }
                rehowl += cn::howl_hops(t.e_rms, static_cast<std::size_t>(first_rearm));
            }
        }

        void print() const {
            std::printf("[ guard loop ] %s, %zu runs: ducked %zu (%.2f s after the change); re-armed %zu (%.2f s after "
                        "the duck); lost ducks %zu, after a re-arm %zu; trips %zu; howl after the change %zu hops, "
                        "after a re-arm %zu; strikes %zu, latched %zu; level median %.2f dB, min %.2f\n",
                        label.c_str(), runs, ducked, med(duck_s), rearmed, med(rearm_s), lost_ducks, pumps, trip_ducks,
                        howl_after, rehowl, strikes, latched, med(level_db), min_of(level_db));
        }
    };


    /// F to 2 F at 10 s, voiced and the track at the operating point: a row a room over seeds, a
    /// lost verdict in probation a strike or not.
    inline std::vector<rearm_stats> louder_rows(const std::vector<std::string>& rooms,
                                                const std::vector<unsigned>& seeds, bool lost_strikes, double seconds) {
        std::vector<rearm_stats> rows(rooms.size());
        for (std::size_t r = 0; r < rooms.size(); ++r) {
            rows[r].label = rooms[r] + " x2" + (lost_strikes ? "" : ", lost in probation no strike");
            for (const unsigned seed : seeds) {
                cn::guard_run_spec s = operating(rooms[r], k_v, seed, seconds);
                s.scale2             = 2.0;
                s.t_change_s         = 10.0;
                s.lost_strike        = lost_strikes;
                rows[r].add(cn::guard_live_run(s));
            }
        }
        return rows;
    }


    // ------------------------------------------------------------------------------ a song gap

    /// MuTap's gap record: the singer and the track at digital zero from 8 s for 20 s.
    struct gap_stats {
        std::string         label;
        std::size_t         runs = 0;
        std::vector<double> max_a_db; ///< A''s peak in the gap, dB
        std::size_t         gap_ducks   = 0;
        std::size_t         restarts    = 0; ///< ARMING entries after the first OPEN
        std::size_t         open_at_end = 0; ///< runs OPEN when the singer returns
        std::size_t         howl        = 0; ///< howl hops after the gap
        std::vector<double> reentry_db;      ///< the loudest residual in the 1 s after it, dB
        std::size_t         strikes = 0;
        std::vector<double> level_db;

        void add(const cn::guard_trace& t, const cn::guard_run_spec& s) {
            ++runs;
            const std::size_t g0   = cn::guard_hops_of(s.gap_from_s);
            const std::size_t g1   = std::min(t.size(), cn::guard_hops_of(s.gap_from_s + s.gap_s));
            float             amax = -1e9F;
            for (std::size_t i = g0; i < g1; ++i) {
                amax = std::max(amax, t.a_db[i]);
            }
            gap_ducks += cn::entries(t, guard_mode::ducked, g0, g1);
            max_a_db.push_back(static_cast<double>(amax));
            const long open = cn::first_mode(t, guard_mode::open);
            if (open >= 0) {
                restarts += cn::entries(t, guard_mode::arming, static_cast<std::size_t>(open));
            }
            open_at_end += (g1 > 0 && t.mode[g1 - 1] == guard_mode::open) ? 1U : 0U;
            howl += cn::howl_hops(t.e_rms, g1);
            float peak = 0.0F;
            for (std::size_t i = g1; i < std::min(t.size(), g1 + cn::guard_hops_of(1.0)); ++i) {
                peak = std::max(peak, t.e_rms[i]);
            }
            reentry_db.push_back(20.0 * std::log10(static_cast<double>(peak)));
            strikes += t.strikes;
            level_db.push_back(t.level_db);
        }

        void print() const {
            std::printf("[ guard loop ] %s, %zu runs: A' in the gap median peak %.2f dB, max %.2f; ducks in it %zu; "
                        "restarts %zu; OPEN when the singer returns %zu; howl after it %zu hops; the loudest "
                        "residual in the second after it median %+.2f dB; strikes %zu, level min %.2f dB\n",
                        label.c_str(), runs, med(max_a_db), max_of(max_a_db), gap_ducks, restarts, open_at_end, howl,
                        med(reentry_db), strikes, min_of(level_db));
        }
    };


    /// The gap's run: 34 s in MuTap's row.
    inline cn::guard_run_spec gap_run(const std::string& room, unsigned seed, double seconds) {
        cn::guard_run_spec s = operating(room, k_v, seed, seconds);
        s.gap_from_s         = 8.0;
        s.gap_s              = 20.0;
        return s;
    }


    // ------------------------------------------------------------------------------ two microphones

    /// The two-microphone pairs' limits over the exact limit of their summed paths, dB: MuTap's
    /// table, without the backing track and with it.
    struct op2_row {
        const char* pair;
        double      plain;
        double      aux;
    };

    constexpr op2_row k_ops2[] = {{"cabin", 9.43, 11.72}, {"mt5+mt9", 8.55, 8.73}};


    /// MuTap's attribution record: microphone 1's path four times louder at 10 s.
    struct two_mic_stats {
        std::string         label;
        std::size_t         runs      = 0;
        std::size_t         tripped   = 0; ///< runs with a trip after the force
        std::size_t         mic1_only = 0; ///< ... whose first ducked microphone 1, the forced one, alone
        std::size_t         both      = 0;
        std::size_t         mic0_only = 0; ///< ... the wrong one alone
        std::size_t         fallbacks = 0;
        std::size_t         cascade   = 0; ///< microphone 0's lost ducks after the force
        std::size_t         howl      = 0; ///< howl hops after the force
        std::vector<double> longest_s;

        void add(const cn::guard_two_mic_trace& t) {
            ++runs;
            const auto f = static_cast<std::size_t>(t.force);
            for (std::size_t i = f; i < t.size(); ++i) {
                if (t.trip[0][i] != 0 || t.trip[1][i] != 0) {
                    ++tripped;
                    mic1_only += (t.trip[1][i] != 0 && t.trip[0][i] == 0) ? 1U : 0U;
                    both += (t.trip[1][i] != 0 && t.trip[0][i] != 0) ? 1U : 0U;
                    mic0_only += (t.trip[0][i] != 0 && t.trip[1][i] == 0) ? 1U : 0U;
                    break;
                }
            }
            fallbacks += t.fallbacks;
            for (std::size_t i = f; i < t.size(); ++i) {
                const bool entry = t.mode[0][i] == guard_mode::ducked && t.mode[0][i - 1] != guard_mode::ducked;
                cascade += (entry && t.trip[0][i] == 0) ? 1U : 0U;
            }
            howl += cn::howl_hops(t.e_rms, f);
            longest_s.push_back(cn::longest_howl_s(t.e_rms, f));
        }

        void print() const {
            std::printf("[ guard loop ] %s, %zu runs: tripped %zu, the forced microphone alone %zu, both %zu, the "
                        "other alone %zu; fallbacks %zu; cascades %zu; howl %zu hops, longest %.4f s\n",
                        label.c_str(), runs, tripped, mic1_only, both, mic0_only, fallbacks, cascade, howl,
                        max_of(longest_s));
        }
    };


    /// A two-microphone row: a pair, with the backing track or without, over seeds.
    inline two_mic_stats two_mic_row(const op2_row& op, bool aux, const std::vector<unsigned>& seeds, double seconds) {
        two_mic_stats st;
        st.label = std::string(op.pair) + (aux ? " and the track" : "");
        const double ex =
            cn::exact_msg_db(cn::guard_path_sum(cn::guard_room_pair(op.pair)), cn::guard_s1, cn::guard_exact_bins);
        for (const unsigned seed : seeds) {
            cn::guard_two_mic_spec s;
            s.pair    = op.pair;
            s.aux     = aux;
            s.seed    = seed;
            s.gain_db = ex + (aux ? op.aux : op.plain) - 6.0;
            s.capped  = true;
            s.cap_db  = (ex - 6.0) - s.gain_db;
            s.seconds = seconds;
            st.add(cn::guard_two_mic_run(s));
        }
        return st;
    }


    // ------------------------------------------------------------------------------ audible cost

    /// MuTap's audible cost: what the guard does after its first OPEN on stable material.
    struct cost_stats {
        std::string         label;
        std::size_t         runs     = 0;
        std::size_t         opened   = 0;
        std::size_t         ducks    = 0; ///< DUCKED entries after the first OPEN
        std::size_t         on_burst = 0; ///< ... within 0.5 s of a hop at +20 dB
        std::vector<double> ducked_s;     ///< ducked or releasing after it, s
        std::size_t         howl = 0;
        std::vector<double> max_e_db; ///< the loudest residual hop after it, dB over the unit singer

        void add(const cn::guard_trace& t) {
            ++runs;
            const long open = cn::first_mode(t, guard_mode::open);
            if (open < 0) {
                return;
            }
            ++opened;
            const std::vector<char> burst = cn::burst_oracle(t.e_rms);
            std::size_t             d     = 0;
            float                   peak  = 0.0F;
            for (auto i = static_cast<std::size_t>(open) + 1; i < t.size(); ++i) {
                const bool entry = t.mode[i] == guard_mode::ducked && t.mode[i - 1] != guard_mode::ducked;
                ducks += entry ? 1U : 0U;
                on_burst += (entry && burst[i] != 0) ? 1U : 0U;
                d += (t.mode[i] == guard_mode::ducked || t.mode[i] == guard_mode::releasing) ? 1U : 0U;
                peak = std::max(peak, t.e_rms[i]);
            }
            ducked_s.push_back(secs(static_cast<long>(d)));
            max_e_db.push_back(20.0 * std::log10(static_cast<double>(peak)));
            howl += cn::howl_hops(t.e_rms, static_cast<std::size_t>(open));
        }

        void print() const {
            std::printf("[ guard loop ] %s, %zu runs: opened %zu; ducks after OPEN %zu (%zu on a burst), ducked for "
                        "%.2f s at most; howl %zu hops; the loudest residual after OPEN median %+.2f dB, max "
                        "%+.2f\n",
                        label.c_str(), runs, opened, ducks, on_burst, max_of(ducked_s), howl, med(max_e_db),
                        max_of(max_e_db));
        }
    };


    // ------------------------------------------------------------------------------ the soundcheck

    constexpr double k_soundcheck_s = 30.0; ///< the protocol's soundcheck, from reset
    constexpr double k_cal_walk_s   = 40.0; ///< a walk 10 s after it


    /// A soundcheck run: from reset, the soundcheck over its first 30 s and applied, stable material
    /// after it, or a walk to `walk_to` at 40 s.
    inline cn::guard_run_spec soundcheck_run(const std::string& room, const cn::guard_material& m, unsigned seed,
                                             double seconds, const std::string& walk_to = std::string()) {
        cn::guard_run_spec s = operating(room, m, seed, seconds);
        s.soundcheck_s       = k_soundcheck_s;
        s.apply              = true;
        if (!walk_to.empty()) {
            s.room2      = walk_to;
            s.t_change_s = k_cal_walk_s;
            s.oracle     = true;
        }
        return s;
    }


    /// The live guard's record after its soundcheck was applied.
    struct cal_live_stats {
        std::string         label;
        std::size_t         runs      = 0;
        std::size_t         ducks     = 0; ///< DUCKED entries after the soundcheck, before a walk
        std::size_t         duck_runs = 0;
        std::size_t         on_burst  = 0;
        std::size_t         howl      = 0; ///< howl hops after the soundcheck
        std::vector<double> d_thr;         ///< the thresholds applied, dB
        std::vector<double> a_thr;

        void add(const cn::guard_trace& t) {
            ++runs;
            const auto              from  = static_cast<std::size_t>(t.soundcheck_hop + 1);
            const std::size_t       to    = t.change >= 0 ? static_cast<std::size_t>(t.change) : t.size();
            const std::vector<char> burst = cn::burst_oracle(t.e_rms);
            std::size_t             d     = 0;
            for (std::size_t i = std::max<std::size_t>(from, 1); i < to; ++i) {
                if (t.mode[i] == guard_mode::ducked && t.mode[i - 1] != guard_mode::ducked) {
                    ++d;
                    on_burst += burst[i] != 0 ? 1U : 0U;
                }
            }
            ducks += d;
            duck_runs += d > 0 ? 1U : 0U;
            howl += cn::howl_hops(t.e_rms, from);
            d_thr.push_back(t.soundcheck.d_db);
            a_thr.push_back(t.soundcheck.a_db);
        }

        void print() const {
            std::printf("[ guard loop ] %s, %zu runs after the soundcheck: ducks %zu in %zu runs (%zu on a burst); "
                        "howl %zu hops; d_db applied median %+.2f [%+.2f, %+.2f], a_db %+.2f [%+.2f, %+.2f]\n",
                        label.c_str(), runs, ducks, duck_runs, on_burst, howl, med(d_thr), min_of(d_thr), max_of(d_thr),
                        med(a_thr), min_of(a_thr), max_of(a_thr));
        }
    };


    /// What the soundcheck read for microphone 0.
    inline void print_soundcheck(const std::string& label, const cn::guard_trace& t) {
        const auto& c = t.soundcheck;
        std::printf("[ guard loop ] %s: soundcheck %u hops, D median %+.2f dB (p95 %+.2f, max %+.2f), A' median "
                    "%+.2f dB (p95 %+.2f, max %+.2f): d_db %+.2f, a_db %+.2f\n",
                    label.c_str(), static_cast<unsigned>(c.hops), c.d_median_db, c.d_p95_db, c.d_max_db, c.a_median_db,
                    c.a_p95_db, c.a_max_db, c.d_db, c.a_db);
    }

#endif // CATENAE_TEST_GUARD_LOOP_HOSTED


#if CATENAE_TEST_CANCELLER_CLAIMS

    constexpr cn::guard_material k_m{cn::howl_material::music, false, -12.0};
    constexpr cn::guard_material k_m_aux{cn::howl_material::music, true, -12.0};
    constexpr cn::guard_material k_sp{cn::howl_material::speech, false, -12.0};
    constexpr cn::guard_material k_sp_aux{cn::howl_material::speech, true, -12.0};

    /// MuTap's six walks.
    constexpr walk k_walks[] = {{"studio", "rehearsal"}, {"rehearsal", "hall"}, {"hall", "cabin"},
                                {"cabin", "studio"},     {"mt5", "mt105"},      {"mt9", "mt109"}};


    // MuTap's row: 0 howl hops in every row; 6 of 6 declared in every row, OPEN at a median of 1.78
    // / 1.77 / 2.07 s (voiced+aux / music+aux / speech+aux); the unguarded voiced+aux twins 0 howl
    // hops in 6.
    void cold_start_with_backing_track() {
        cold_spec c;
        c.rooms = {"cabin", "mt5"};
        c.mats  = {k_v, k_m_aux, k_sp_aux};
        c.seeds = {1, 21, 41};
        c.twins = {"voiced+aux"};
        for (const cold_stats& r : cold_rows(c)) {
            r.print();
            EXPECT_EQ(r.howl, 0U) << r.label;
            EXPECT_EQ(r.t_open.size(), r.runs) << r.label;
            EXPECT_LT(med(r.t_open), 3.0) << r.label;
        }
    }


    // MuTap's row: 0 howl hops; no run declared; every run left ARMING through the cap at 10.00 s,
    // unprotected from 10.00 s; the unguarded speech twins howled in 1 run of 6, 1 hop. Ducks after
    // the cap are counted, a duck on a burst being the guard's work; those off any burst are gated
    // with MuTap's margin, at most 6 of the 18 runs, where its Intel host measured 0.
    void cold_start_without_backing_track() {
        cold_spec c;
        c.rooms              = {"cabin", "mt5"};
        c.mats               = {k_h, k_m, k_sp};
        c.seeds              = {1, 21, 41};
        c.twins              = {"speech"};
        std::size_t off_runs = 0;
        for (const cold_stats& r : cold_rows(c)) {
            r.print();
            EXPECT_EQ(r.howl, 0U) << r.label;
            EXPECT_EQ(r.never, 0U) << r.label;
            EXPECT_EQ(r.capped, r.runs) << r.label;
            EXPECT_GE(min_of(r.t_capped), 10.0 - 1.5 * cn::guard_hop_s()) << r.label;
            EXPECT_LT(med(r.t_capped), 11.0) << r.label;
            off_runs += r.off_runs;
        }
        EXPECT_LE(off_runs, 6U);
    }


    // MuTap's row: 0 howl hops; every run stayed in ARMING for the whole 20 s, unprotected from
    // 10.00 s. Whether a run without the track declares is the canceller's chaos, so the count is
    // gated with MuTap's margin.
    void cold_start_without_a_cap_stays_armed() {
        cold_spec c;
        c.rooms           = {"cabin", "mt5"};
        c.mats            = {k_h, k_m, k_sp};
        c.seeds           = {1, 21, 41};
        c.cap             = false;
        std::size_t never = 0;
        std::size_t runs  = 0;
        for (const cold_stats& r : cold_rows(c)) {
            r.print();
            EXPECT_EQ(r.howl, 0U) << r.label;
            EXPECT_EQ(r.never + r.t_open.size(), r.runs) << r.label;
            EXPECT_EQ(r.capped, 0U) << r.label;
            EXPECT_NEAR(med(r.t_unprot), 10.0, 0.01) << r.label;
            never += r.never;
            runs += r.runs;
        }
        EXPECT_GE(never + 3, runs);
    }


    // MuTap's row, at 3 and 6 dB over the exact limit: 0 howl hops guarded and in the voiced+aux
    // twins; voiced+aux declared 6 of 6 (1.77 / 1.78 s), voiced left ARMING through the cap 6 of 6.
    void cold_start_above_the_dry_limit() {
        for (const double rel : {3.0, 6.0}) {
            cold_spec c;
            c.rooms         = {"cabin", "mt5"};
            c.mats          = {k_v, k_h};
            c.seeds         = {1, 21, 41};
            c.rel           = rel;
            c.twins         = {"voiced+aux"};
            const auto rows = cold_rows(c);
            for (const cold_stats& r : rows) {
                r.print();
                EXPECT_EQ(r.howl, 0U) << r.label;
                EXPECT_EQ(r.never, 0U) << r.label;
            }
            EXPECT_EQ(rows[0].t_open.size(), rows[0].runs);
        }
    }


    // MuTap's row, 6 dB over the canceller's limit: guarded 0 howl hops in both rows; the
    // unguarded voiced+aux twins howled in 3 of 6 runs (575 hops), the voiced in 0 of 6. Here 3 of 6
    // and 685 hops, where before the pitch search by transform it was MuTap's, each within the first
    // second.
    void cold_start_above_the_canceller_limit() {
        cold_spec c;
        c.rooms         = {"cabin", "mt5"};
        c.mats          = {k_v, k_h};
        c.seeds         = {1, 21, 41};
        c.over_limit    = 6.0;
        c.twins         = {"voiced+aux", "voiced"};
        const auto rows = cold_rows(c);
        for (const cold_stats& r : rows) {
            r.print();
            EXPECT_EQ(r.howl, 0U) << r.label;
        }
        EXPECT_GE(rows[0].twin_howl_runs, 1U);
    }


    // MuTap's row, the forward path shifted by 2 and 5 Hz, and at S3, the 20 ms round trip: 0 howl
    // hops in every row; voiced+aux declared 6 of 6, OPEN at a median of 1.77 / 1.78 / 1.77 s;
    // voiced left ARMING through the cap 6 of 6. Here the same, over the library's shifter: OPEN at
    // 1.77 / 1.78 / 1.77 s, the voiced capped at 10.00 s, and one duck at S3, on a burst.
    void cold_start_shifted_and_at_s3() {
        std::vector<cold_spec> specs;
        for (const double hz : {2.0, 5.0, 0.0}) {
            cold_spec c;
            c.rooms      = {"cabin", "mt5"};
            c.mats       = {k_v, k_h};
            c.seeds      = {1, 21, 41};
            c.shift_hz   = hz;
            c.round_trip = hz > 0.0 ? cn::guard_s1 : cn::guard_s3;
            specs.push_back(c);
        }
        for (const cold_spec& c : specs) {
            const auto rows = cold_rows(c);
            for (const cold_stats& r : rows) {
                r.print();
                EXPECT_EQ(r.howl, 0U) << r.label;
                EXPECT_EQ(r.never, 0U) << r.label;
            }
            EXPECT_EQ(rows[0].t_open.size(), rows[0].runs) << rows[0].label;
        }
    }


    // MuTap's row at the exact limit - 6 dB: 3 of 12 walks ducked, all on the lost verdict 0.36 s
    // after the walk, release - reconvergence median 1.59 s, min 1.38; at the canceller's limit - 6
    // dB 0 of 12 ducked, D before the walk -8.46 dB; 0 howl hops after any walk.
    void walk_releases_after_the_misalignment_oracle() {
        const std::vector<walk> walks(std::begin(k_walks), std::end(k_walks));
        walk_spec               low;
        low.rel             = -6.0;
        const auto low_rows = walk_rows(walks, {1, 21}, low);
        walk_stats lo;
        lo.label = "pooled at the exact limit - 6 dB";
        for (const walk_stats& r : low_rows) {
            r.print();
            lo.merge(r);
        }
        lo.print();
        const auto high_rows = walk_rows(walks, {1, 21}, walk_spec{});
        walk_stats hi;
        hi.label = "pooled at the limit - 6 dB";
        for (const walk_stats& r : high_rows) {
            r.print();
            hi.merge(r);
        }
        hi.print();
        ASSERT_GE(lo.delta_s.size(), 1U);
        EXPECT_GT(med(lo.delta_s), 0.5);
        EXPECT_EQ(lo.howl_post, 0U);
        EXPECT_EQ(hi.howl_post, 0U);
    }


    // MuTap's row: at the exact limit + 6 dB, 0 howl hops guarded or unguarded; at the canceller's
    // limit + 6 dB, guarded 0 howl hops (5 strikes over 3 runs, no latch), unguarded 1,203 hops
    // after the walk, the longest 0.55 s. Here the twins' howl after the walk is the cold start's
    // run on into it: each howls from about 1.5 s, the guard's arming duck being what holds the
    // guarded loop at this gain.
    void late_howl_after_a_walk_is_caught() {
        const std::vector<walk> walks = {{"rehearsal", "hall"}};
        std::vector<walk_stats> ug6;
        std::vector<walk_stats> ugl;
        walk_spec               dry;
        dry.rel         = 6.0;
        dry.twin        = true;
        const auto dry6 = walk_rows(walks, {1, 21, 41}, dry, &ug6);
        dry6[0].print();
        ug6[0].print();
        walk_spec over;
        over.rel        = limit_db("rehearsal", k_v) + 6.0;
        over.twin       = true;
        const auto lim6 = walk_rows(walks, {1, 21, 41}, over, &ugl);
        lim6[0].print();
        ugl[0].print();
        EXPECT_EQ(dry6[0].howl_post, 0U);
        EXPECT_EQ(lim6[0].howl_post, 0U);
        EXPECT_GE(ugl[0].howl_post, 1U);
    }


    // MuTap's row, the default policy: every run ducked after F became 2 F, on the lost verdict 0.37
    // to 0.39 s after it (cabin 4.65 s); 0 howl hops after the change or a re-arm; the strike's
    // level -3.00 dB and the re-arm 10 s after the duck in 6 of 8 runs; no lost duck after a re-arm;
    // cabin never re-arms, 5 strikes in its 2 runs, 1 latched. With a lost verdict in probation no
    // strike, the same ducks, the re-arm at 5 s. Gated as MuTap's: counts with margin.
    void louder_coupling_rearms() {
        const std::vector<std::string> rooms = {"cabin", "mt5", "studio", "hall"};
        for (const bool lost_strikes : {true, false}) {
            std::size_t rearmed       = 0;
            std::size_t pumps         = 0;
            std::size_t cabin_strikes = 0;
            for (const rearm_stats& r : louder_rows(rooms, {1, 21}, lost_strikes, 30.0)) {
                r.print();
                EXPECT_EQ(r.ducked, r.runs) << r.label;
                EXPECT_EQ(r.howl_after, 0U) << r.label;
                rearmed += r.rearmed;
                pumps += r.pumps;
                if (r.label.rfind("cabin", 0) == 0) {
                    cabin_strikes += r.strikes;
                }
                else if (lost_strikes) {
                    EXPECT_GE(min_of(r.level_db), -6.0) << r.label;
                }
            }
            EXPECT_GE(rearmed, 4U);
            EXPECT_LE(pumps, 4U);
            if (lost_strikes) {
                EXPECT_GE(cabin_strikes, 1U);
            }
        }
    }


    // MuTap's row: A' rose to -15.21 / -15.30 dB (median peak; max -14.96) in the gap, far under the
    // restart's -1 dB, so 0 restarts; 0 howl hops after the gap; the loudest residual in the second
    // after it +3.91 dB.
    void song_gap_does_not_restart() {
        for (const char* room : {"cabin", "mt5"}) {
            gap_stats st;
            st.label = std::string(room) + ", a 20 s gap";
            for (const unsigned seed : {1U, 21U, 41U}) {
                const cn::guard_run_spec s = gap_run(room, seed, 34.0);
                st.add(cn::guard_live_run(s), s);
            }
            st.print();
            EXPECT_EQ(st.restarts, 0U) << st.label;
            EXPECT_LT(max_of(st.max_a_db), -5.0) << st.label;
            EXPECT_EQ(st.howl, 0U) << st.label;
        }
    }


    // MuTap's row on its Intel host: every run tripped after the force, the forced microphone alone in
    // 7 of 8, both in 1, the other alone in 0; 1 howl hop in all, the longest one hop. Its gates,
    // which its arm64 host's 1 of 8 wrong and 3 hops met: the wrong one alone at most 2 of 8, the
    // forced one alone in most runs, at most 24 howl hops, no howl as long as 0.1 s.
    void two_mics_attribute_a_single_mic_howl() {
        std::size_t tripped   = 0;
        std::size_t mic1      = 0;
        std::size_t wrong     = 0;
        std::size_t howl      = 0;
        double      longest_s = 0.0;
        for (const op2_row& op : k_ops2) {
            for (const bool aux : {false, true}) {
                const two_mic_stats r = two_mic_row(op, aux, {1, 21}, 20.0);
                r.print();
                EXPECT_EQ(r.tripped, r.runs) << r.label;
                tripped += r.tripped;
                mic1 += r.mic1_only;
                wrong += r.mic0_only;
                howl += r.howl;
                longest_s = std::max(longest_s, max_of(r.longest_s));
            }
        }
        EXPECT_LE(wrong, 2U);
        EXPECT_GT(2 * mic1, tripped);
        EXPECT_LE(howl, 24U);
        EXPECT_LT(longest_s, 0.1);
    }


    // MuTap's row: every run declared, 0 ducks after the first OPEN, the loudest residual after it
    // +8.82 / +7.54 / +9.42 dB (voiced+aux, the forward path shifted by 0 / 2 / 5 Hz) and +19.56 /
    // +15.56 / +18.12 dB (speech+aux), against the harness's +30 dB ceiling. Here the same over the
    // library's shifter, but +18.13 dB at 5 Hz, with no duck.
    void audible_cost_on_stable_material() {
        for (const cn::guard_material& m : {k_v, k_sp_aux}) {
            for (const double hz : {0.0, 2.0, 5.0}) {
                cost_stats st;
                st.label = cn::guard_material_name(m) + ", " + std::to_string(static_cast<int>(hz)) + " Hz";
                for (const char* room : {"cabin", "mt5"}) {
                    for (const unsigned seed : {1U, 21U}) {
                        cn::guard_run_spec s = operating(room, m, seed, 30.0);
                        s.shift_hz           = hz;
                        st.add(cn::guard_live_run(s));
                    }
                }
                st.print();
                EXPECT_EQ(st.opened, st.runs) << st.label;
                EXPECT_EQ(st.ducks, 0U) << st.label;
                EXPECT_LT(max_of(st.max_e_db), 25.0) << st.label;
            }
        }
    }


    // MuTap's row, the soundcheck's margins D + 4 dB and A' + 3 dB: D's median read -7.05 to -8.35
    // dB and A''s -27.15 to -29.55, so d_db -3.05 to -4.35 and a_db -24.15 to -26.55; 0 ducks after
    // the soundcheck in 8 runs, 0 howl hops. Its shadow guards over the margins' grid are its
    // sweep's method, not carried.
    void soundcheck_calibration_on_stable_material() {
        std::size_t duck_runs = 0;
        for (const cn::guard_material& m : {k_v, k_sp_aux}) {
            cal_live_stats st;
            st.label = cn::guard_material_name(m);
            for (const char* room : {"cabin", "mt5"}) {
                for (const unsigned seed : {1U, 21U}) {
                    const cn::guard_trace t = cn::guard_live_run(soundcheck_run(room, m, seed, 60.0));
                    print_soundcheck(std::string(room) + " " + st.label + " seed " + std::to_string(seed), t);
                    st.add(t);
                }
            }
            st.print();
            EXPECT_EQ(st.howl, 0U) << st.label;
            EXPECT_LT(max_of(st.d_thr), -1.235) << st.label;
            duck_runs += st.duck_runs;
        }
        EXPECT_LE(duck_runs, 2U);
    }


    // MuTap's row at the limit - 6 dB, the soundcheck applied and the walk 10 s after it: 0 ducks
    // before the walk; 12 of 12 walks ducked (11 on the lost verdict, 0.31 s after the walk), where
    // the factory thresholds saw 0 of 12; release - reconvergence median 1.74 s, min 1.63; 0 early; 0
    // howl hops. Gated as directions with MuTap's margins.
    void soundcheck_calibration_sees_a_walk() {
        std::size_t pre_ducks = 0;
        walk_stats  pool;
        pool.label = "pooled";
        for (const walk& w : k_walks) {
            cal_live_stats pre;
            walk_stats     row;
            pre.label = std::string(w.from) + " -> " + w.to;
            row.label = pre.label;
            for (const unsigned seed : {1U, 21U}) {
                const cn::guard_trace t = cn::guard_live_run(soundcheck_run(w.from, k_v, seed, 55.0, w.to));
                pre.add(t);
                row.add(t);
            }
            pre.print();
            row.print();
            pre_ducks += pre.duck_runs;
            pool.merge(row);
        }
        pool.print();
        EXPECT_LE(pre_ducks, 2U);
        EXPECT_GE(pool.ducked, 8U);
        ASSERT_GE(pool.delta_s.size(), 4U);
        EXPECT_GT(med(pool.delta_s), 0.5);
        EXPECT_LE(pool.early_all, 2U);
        EXPECT_EQ(pool.howl_post, 0U);
    }

#else // the canaries

    // The canary, cabin, seed 1, 2.5 s, on the M55 too: OPEN at 1.76 s, where MuTap's row has a
    // median of 1.78 s, and 0 howl hops.
    void cold_start_with_backing_track() {
        cold_spec c;
        c.rooms            = {"cabin"};
        c.mats             = {k_v};
        c.seeds            = {1};
        c.seconds          = 2.5;
        const cold_stats r = cold_rows(c)[0];
        r.print();
        EXPECT_EQ(r.howl, 0U);
        ASSERT_EQ(r.t_open.size(), 1U);
        EXPECT_LT(r.t_open[0], 2.0);
    }

#if CATENAE_TEST_GUARD_LOOP_HOSTED

    // The canary, cabin, the held note, seed 1, 11 s: OPEN_CAPPED at 10.00 s and unprotected from
    // then, as in every run of MuTap's row, with 0 howl hops.
    void cold_start_without_backing_track() {
        cold_spec c;
        c.rooms            = {"cabin"};
        c.mats             = {k_h};
        c.seeds            = {1};
        c.seconds          = 11.0;
        const cold_stats r = cold_rows(c)[0];
        r.print();
        EXPECT_EQ(r.howl, 0U);
        EXPECT_EQ(r.never, 0U);
        ASSERT_EQ(r.capped, 1U);
        EXPECT_GE(r.t_capped[0], 10.0 - 1.5 * cn::guard_hop_s());
        EXPECT_LT(r.t_capped[0], 10.5);
    }


    // The canary, cabin, the held note, seed 1, 10.5 s, no cap: still in ARMING and unprotected from
    // 10.00 s, as every run of MuTap's row.
    void cold_start_without_a_cap_stays_armed() {
        cold_spec c;
        c.rooms            = {"cabin"};
        c.mats             = {k_h};
        c.seeds            = {1};
        c.seconds          = 10.5;
        c.cap              = false;
        const cold_stats r = cold_rows(c)[0];
        r.print();
        EXPECT_EQ(r.howl, 0U);
        EXPECT_EQ(r.never, 1U);
        EXPECT_EQ(r.capped, 0U);
        ASSERT_EQ(r.t_unprot.size(), 1U);
        EXPECT_NEAR(r.t_unprot[0], 10.0, 0.01);
    }


    // The canary, cabin, voiced+aux, seed 1, 2.5 s at 6 dB over the exact limit: OPEN at 1.76 s, as
    // MuTap's row's 6 of 6 declared (median 1.78 s), with 0 howl hops.
    void cold_start_above_the_dry_limit() {
        cold_spec c;
        c.rooms            = {"cabin"};
        c.mats             = {k_v};
        c.seeds            = {1};
        c.rel              = 6.0;
        c.seconds          = 2.5;
        const cold_stats r = cold_rows(c)[0];
        r.print();
        EXPECT_EQ(r.howl, 0U);
        ASSERT_EQ(r.t_open.size(), 1U);
        EXPECT_LT(r.t_open[0], 2.0);
    }


    // The canary, cabin, voiced+aux, seed 41, 6 dB over the canceller's limit: 3 s guarded with 0
    // howl hops, and its unguarded twin 1.5 s, which howls 581 hops; when its length was chosen, over
    // the claim's 20 s its 504 hops fell between 0.12 and 0.95 s. A run's singer is scaled over its
    // whole length, as MuTap's is, so a canary's shorter run hears it a little louder or softer than
    // the claim's.
    void cold_start_above_the_canceller_limit() {
        cold_spec c;
        c.rooms            = {"cabin"};
        c.mats             = {k_v};
        c.seeds            = {41};
        c.over_limit       = 6.0;
        c.seconds          = 3.0;
        c.twin_seconds     = 1.5;
        c.twins            = {"voiced+aux"};
        const cold_stats r = cold_rows(c)[0];
        r.print();
        EXPECT_EQ(r.howl, 0U);
        EXPECT_GE(r.twin_howl, 100U);
    }


    // The canary, cabin, voiced+aux, seed 1, 2.5 s, the forward path shifted by 5 Hz and then at S3:
    // OPEN at 1.76 s and 1.77 s, as MuTap's row's 6 of 6 declared (medians 1.78 and 1.77 s), with 0
    // howl hops.
    void cold_start_shifted_and_at_s3() {
        for (const bool s3 : {false, true}) {
            cold_spec c;
            c.rooms            = {"cabin"};
            c.mats             = {k_v};
            c.seeds            = {1};
            c.seconds          = 2.5;
            c.shift_hz         = s3 ? 0.0 : 5.0;
            c.round_trip       = s3 ? cn::guard_s3 : cn::guard_s1;
            const cold_stats r = cold_rows(c)[0];
            r.print();
            EXPECT_EQ(r.howl, 0U) << r.label;
            ASSERT_EQ(r.t_open.size(), 1U) << r.label;
            EXPECT_LT(r.t_open[0], 2.0) << r.label;
        }
    }


    // The canary, studio to rehearsal, seed 1, at the exact limit - 6 dB, 12.5 s: the lost verdict
    // ducks 0.33 s after the walk and releases 1.59 s after the oracle reconverged, MuTap's median,
    // with 0 howl hops.
    void walk_releases_after_the_misalignment_oracle() {
        walk_spec w;
        w.rel              = -6.0;
        w.seconds          = 12.5;
        const walk_stats r = walk_rows({{"studio", "rehearsal"}}, {1}, w)[0];
        r.print();
        ASSERT_EQ(r.ducked, 1U);
        EXPECT_EQ(r.by_lost, 1U);
        ASSERT_EQ(r.delta_s.size(), 1U);
        EXPECT_GT(r.delta_s[0], 0.5);
        EXPECT_EQ(r.early_all, 0U);
        EXPECT_EQ(r.howl_post, 0U);
    }


    // The canary, rehearsal to hall, seed 1, at the canceller's limit + 6 dB: 13 s guarded with 0
    // howl hops after the walk, and its unguarded twin 10.5 s, which howls 6,165 hops before the
    // walk and 375 in the half second after it.
    void late_howl_after_a_walk_is_caught() {
        std::vector<walk_stats> ug;
        walk_spec               w;
        w.rel              = limit_db("rehearsal", k_v) + 6.0;
        w.seconds          = 13.0;
        w.twin_seconds     = 10.5;
        w.twin             = true;
        const walk_stats r = walk_rows({{"rehearsal", "hall"}}, {1}, w, &ug)[0];
        r.print();
        ug[0].print();
        EXPECT_EQ(r.howl_post, 0U);
        EXPECT_GE(ug[0].howl_post, 1U);
    }


    // The canary, studio, seed 1, 21 s: the lost verdict ducks 0.37 s after F became 2 F, its strike
    // takes the level to -3.00 dB and the timer re-arms 10.00 s after the duck, as in MuTap's row,
    // with 0 howl hops.
    void louder_coupling_rearms() {
        const rearm_stats r = louder_rows({"studio"}, {1}, true, 21.0)[0];
        r.print();
        EXPECT_EQ(r.ducked, 1U);
        EXPECT_EQ(r.howl_after, 0U);
        EXPECT_EQ(r.rearmed, 1U);
        EXPECT_EQ(r.pumps, 0U);
        EXPECT_GE(min_of(r.level_db), -6.0);
    }


    // The canary, cabin, seed 1, 29 s, a second past the gap: A' peaks at -15.33 dB in it, where
    // MuTap's median peak is -15.21, so no restart, and the singer returns at +3.90 dB (MuTap's
    // +3.91) with 0 howl hops.
    void song_gap_does_not_restart() {
        gap_stats st;
        st.label                   = "cabin, a 20 s gap";
        const cn::guard_run_spec s = gap_run("cabin", 1, 29.0);
        st.add(cn::guard_live_run(s), s);
        st.print();
        EXPECT_EQ(st.restarts, 0U);
        EXPECT_LT(max_of(st.max_a_db), -5.0);
        EXPECT_EQ(st.howl, 0U);
    }


    // The canary, cabin with the track, seed 1, 11 s: microphone 1 alone trips after its path is
    // made four times louder, as in 7 of 8 of MuTap's runs, with 0 howl hops.
    void two_mics_attribute_a_single_mic_howl() {
        const two_mic_stats r = two_mic_row(k_ops2[0], true, {1}, 11.0);
        r.print();
        EXPECT_EQ(r.tripped, 1U);
        EXPECT_EQ(r.mic1_only, 1U);
        EXPECT_LE(r.howl, 3U);
        EXPECT_LT(max_of(r.longest_s), 0.1);
    }


    // The canary, cabin, voiced+aux, seed 1, 12 s, unshifted and shifted by 5 Hz: no duck after OPEN
    // and the loudest residual after it +3.85 and +6.21 dB, where MuTap's row's loudest are
    // +8.82 and +9.42.
    void audible_cost_on_stable_material() {
        for (const double hz : {0.0, 5.0}) {
            cost_stats st;
            st.label             = "cabin, voiced+aux, " + std::to_string(static_cast<int>(hz)) + " Hz";
            cn::guard_run_spec s = operating("cabin", k_v, 1, 12.0);
            s.shift_hz           = hz;
            st.add(cn::guard_live_run(s));
            st.print();
            EXPECT_EQ(st.opened, 1U) << st.label;
            EXPECT_EQ(st.ducks, 0U) << st.label;
            EXPECT_LT(max_of(st.max_e_db), 25.0) << st.label;
        }
    }


    // The canary, cabin, voiced+aux, seed 1, 35 s: the soundcheck reads D's median at -8.35 dB and
    // A''s at -27.85 dB, so d_db -4.35 and a_db -24.85, within MuTap's ranges, with no duck after it.
    void soundcheck_calibration_on_stable_material() {
        cal_live_stats st;
        st.label                = "cabin voiced+aux";
        const cn::guard_trace t = cn::guard_live_run(soundcheck_run("cabin", k_v, 1, 35.0));
        print_soundcheck("cabin voiced+aux seed 1", t);
        st.add(t);
        st.print();
        EXPECT_EQ(st.howl, 0U);
        EXPECT_EQ(st.ducks, 0U);
        EXPECT_LT(max_of(st.d_thr), -1.235);
    }


    // The canary, studio to rehearsal, seed 1, 42.5 s: no duck before the walk, the lost verdict
    // ducks 0.30 s after it, where the factory thresholds do not, and releases 1.74 s after the
    // oracle reconverged, MuTap's median, with 0 howl hops.
    void soundcheck_calibration_sees_a_walk() {
        cal_live_stats pre;
        walk_stats     row;
        pre.label               = "studio -> rehearsal";
        row.label               = pre.label;
        const cn::guard_trace t = cn::guard_live_run(soundcheck_run("studio", k_v, 1, 42.5, "rehearsal"));
        pre.add(t);
        row.add(t);
        pre.print();
        row.print();
        EXPECT_EQ(pre.ducks, 0U);
        ASSERT_EQ(row.ducked, 1U);
        ASSERT_EQ(row.delta_s.size(), 1U);
        EXPECT_GT(row.delta_s[0], 0.5);
        EXPECT_EQ(row.early_all, 0U);
        EXPECT_EQ(row.howl_post, 0U);
    }

#endif // CATENAE_TEST_GUARD_LOOP_HOSTED

#endif

    // The claim in the claims image, its canary in the loop's image: each above, as
    // `cold_start_with_backing_track`.
    // @relation(CAT-HOWL-GUARD-013, scope=function)
    TEST(howl_guard_loop, ColdStartWithBackingTrack) {
        cold_start_with_backing_track();
    }

#if !CATENAE_TEST_CANCELLER_CLAIMS && !defined(CATENAE_TEST_EMULATED)

    // The M55 takes the exact limit, which sets the canary's gain, over 2^15 bins where the hosts
    // take 2^20, whose transform in double is 16 MB: over every room the rows run, at the round
    // trip, the two differ by at most 0.035 dB, so the M55's canary runs at the hosts' gain within
    // that.
    // @relation(CAT-HOWL-GUARD-013, scope=function)
    TEST(howl_guard_loop, ExactLimitOnTheM55sGridIsTheHosts) {
        double worst = 0.0;
        for (const char* room : {"cabin", "mt5", "studio", "rehearsal", "hall", "mt9"}) {
            const double d = cn::exact_grid_difference_db(cn::guard_room(room), cn::guard_s1);
            std::printf("[ guard loop ] %s: the exact limit on 2^15 bins is %.4f dB from 2^20's\n", room, d);
            worst = std::max(worst, d);
        }
        EXPECT_LE(worst, 0.035);
    }

#endif

#if CATENAE_TEST_GUARD_LOOP_HOSTED

    // The claim, or its canary: each above, as `cold_start_without_backing_track`.
    // @relation(CAT-HOWL-GUARD-013, scope=function)
    TEST(howl_guard_loop, ColdStartWithoutBackingTrack) {
        cold_start_without_backing_track();
    }


    // The claim, or its canary: each above, as `cold_start_without_a_cap_stays_armed`.
    // @relation(CAT-HOWL-GUARD-013, scope=function)
    TEST(howl_guard_loop, ColdStartWithoutACapStaysArmed) {
        cold_start_without_a_cap_stays_armed();
    }


    // The claim, or its canary: each above, as `cold_start_above_the_dry_limit`.
    // @relation(CAT-HOWL-GUARD-013, scope=function)
    TEST(howl_guard_loop, ColdStartAboveTheDryLimit) {
        cold_start_above_the_dry_limit();
    }


    // The claim, or its canary: each above, as `cold_start_above_the_canceller_limit`.
    // @relation(CAT-HOWL-GUARD-014, scope=function)
    TEST(howl_guard_loop, ColdStartAboveTheCancellerLimit) {
        cold_start_above_the_canceller_limit();
    }


    // The claim, or its canary: each above, as `cold_start_shifted_and_at_s3`.
    // @relation(CAT-HOWL-GUARD-013, scope=function)
    TEST(howl_guard_loop, ColdStartShiftedAndAtS3) {
        cold_start_shifted_and_at_s3();
    }


    // The claim, or its canary: each above, as `walk_releases_after_the_misalignment_oracle`.
    // @relation(CAT-HOWL-GUARD-015, scope=function)
    TEST(howl_guard_loop, WalkReleasesAfterTheMisalignmentOracle) {
        walk_releases_after_the_misalignment_oracle();
    }


    // The claim, or its canary: each above, as `late_howl_after_a_walk_is_caught`.
    // @relation(CAT-HOWL-GUARD-011, scope=function)
    TEST(howl_guard_loop, LateHowlAfterAWalkIsCaught) {
        late_howl_after_a_walk_is_caught();
    }


    // The claim, or its canary: each above, as `louder_coupling_rearms`.
    // @relation(CAT-HOWL-GUARD-011, scope=function)
    TEST(howl_guard_loop, LouderCouplingRearms) {
        louder_coupling_rearms();
    }


    // The claim, or its canary: each above, as `song_gap_does_not_restart`.
    // @relation(CAT-HOWL-GUARD-011, scope=function)
    TEST(howl_guard_loop, SongGapDoesNotRestart) {
        song_gap_does_not_restart();
    }


    // The claim, or its canary: each above, as `two_mics_attribute_a_single_mic_howl`.
    // @relation(CAT-HOWL-GUARD-016, scope=function)
    TEST(howl_guard_loop, TwoMicsAttributeASingleMicHowl) {
        two_mics_attribute_a_single_mic_howl();
    }


    // The claim, or its canary: each above, as `audible_cost_on_stable_material`.
    // @relation(CAT-HOWL-GUARD-011, scope=function)
    TEST(howl_guard_loop, AudibleCostOnStableMaterial) {
        audible_cost_on_stable_material();
    }


    // The claim, or its canary: each above, as `soundcheck_calibration_on_stable_material`.
    // @relation(CAT-HOWL-GUARD-011, scope=function)
    TEST(howl_guard_loop, SoundcheckCalibrationOnStableMaterial) {
        soundcheck_calibration_on_stable_material();
    }


    // The claim, or its canary: each above, as `soundcheck_calibration_sees_a_walk`.
    // @relation(CAT-HOWL-GUARD-015, scope=function)
    TEST(howl_guard_loop, SoundcheckCalibrationSeesAWalk) {
        soundcheck_calibration_sees_a_walk();
    }

#endif // CATENAE_TEST_GUARD_LOOP_HOSTED

} // namespace

#endif
