/// @file test_feedback_feeds.cpp
/// @brief Several feeds: a loop whose forward chain fans one bus out to two loudspeakers, each with
/// its own monitor gain and frequency shifter, around a canceller of two references.
//
// Copyright 2026 Timothy Place
//
// The design's 7.7, measured as 12.6 asks, over feeds_loop.h: the feedback preset behind the speech
// prewhitening, the Kalman core, the coupled Kalman core or the NLMS core, in the cabin's pair (its
// fixture at offsets 0 and 256) and in mt5+mt9, at a round trip of S1. Three scenes play one room
// at unit mix: one feed of the two paths' sum shifted by 2 Hz, the scene each two-feed scene is
// measured against; two feeds both shifted by 2 Hz, their paths not unique; and two feeds shifted
// by 2 and -2 Hz. Each scene converges for 20 s at the sum's exact limit less 3 dB, its
// misalignments are read from the true room, and its stable gain is bisected to 0.5 dB on copies of
// the converged loop, each a 2 s probe of a second seed, over the sum's exact limit, and the same
// of a loop whose canceller holds 0, what the shifts hold alone. On speech, at the limit plus 6 dB,
// where the canceller alone holds the loop, the monitor mix turns the second feed down to a
// quarter, and a loop converged at a quarter turns it back up (one feed's room changes the same
// way): the feedback the canceller leaves is measured over the second before, at its loudest 0.1 s
// in the two after, and over the last four of ten.
//
// Built with CATENAE_TEST_CLAIMS, in `catenae_tests_feedback_claims`, a claim runs both rooms, the
// three scenes and five seed sets (7, 27, 47, 67 and 87) on up to four threads and gates on each
// room's medians; built without it, in `catenae_tests_feedback`, its canary runs the cabin, the feeds
// apart and set 7 alone, a long check on the hosted legs, gated on its one value.

#include <array>
#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

#if defined(CATENAE_TEST_CLAIMS)
#include <algorithm>
#include <atomic>
#include <thread>
#endif

#include <gtest/gtest.h>

#include "cancellers/feeds_loop.h"

#if CATENAE_TEST_CANCELLER_CLAIMS || (CATENAE_TEST_CANCELLER_LONG && !defined(CATENAE_TEST_EMULATED))

namespace {

    namespace cn = catenae_test::cancellers;

    /// The seed sets: the claim's five, the canary's first.
    constexpr unsigned sets = CATENAE_TEST_CANCELLER_CLAIMS ? cn::claim_seed_sets : 1u;

    /// The rooms and scenes: the claim's, the canary's.
    const std::vector<std::string>& room_names() {
        static const std::vector<std::string> names = CATENAE_TEST_CANCELLER_CLAIMS
                                                          ? std::vector<std::string>{"cabin", "mt5+mt9"}
                                                          : std::vector<std::string>{"cabin"};
        return names;
    }

    const std::vector<cn::feeds_scene>& scenes() {
        static const std::vector<cn::feeds_scene> all =
            CATENAE_TEST_CANCELLER_CLAIMS
                ? std::vector<cn::feeds_scene>{cn::feeds_one, cn::feeds_equal, cn::feeds_apart}
                : std::vector<cn::feeds_scene>{cn::feeds_apart};
        return all;
    }


    /// f of each of n jobs: the claim's on up to four threads, the canary's on this thread.
    template <typename F>
    void for_each_job(std::size_t n, F f) {
#if CATENAE_TEST_CANCELLER_CLAIMS
        const unsigned           hardware = std::thread::hardware_concurrency();
        const std::size_t        workers  = std::min<std::size_t>(n, std::min(4u, hardware > 0 ? hardware : 1u));
        std::atomic<std::size_t> next{0};
        std::vector<std::thread> pool;
        for (std::size_t w = 0; w < workers; ++w) {
            pool.emplace_back([&] {
                for (std::size_t job = next++; job < n; job = next++) {
                    f(job);
                }
            });
        }
        for (std::thread& t : pool) {
            t.join();
        }
#else
        for (std::size_t job = 0; job < n; ++job) {
            f(job);
        }
#endif
    }


    /// Every scene in every room over the seed sets: results[room][scene][set].
    using results = std::vector<std::vector<std::vector<cn::feeds_result>>>;

    template <typename Core>
    results run_all(const std::vector<cn::feeds_room>& rooms, cn::howl_material material, bool changes) {
        const std::size_t n_scenes = scenes().size();
        results           r(rooms.size(),
                            std::vector<std::vector<cn::feeds_result>>(n_scenes, std::vector<cn::feeds_result>(sets)));
        for_each_job(rooms.size() * n_scenes * sets, [&](std::size_t job) {
            const std::size_t set   = job % sets;
            const std::size_t scene = (job / sets) % n_scenes;
            const std::size_t room  = job / (sets * n_scenes);
            r[room][scene][set]     = cn::feeds_run<Core>(rooms[room], scenes()[scene], material,
                                                          cn::seed_in_set(7, static_cast<unsigned>(set)), changes);
        });
        return r;
    }


    /// The rooms, their exact limits computed once.
    std::vector<cn::feeds_room> make_rooms() {
        std::vector<cn::feeds_room> rooms;
        for (const std::string& name : room_names()) {
            rooms.push_back(cn::make_feeds_room(name));
        }
        return rooms;
    }


    /// A field of a scene's results by set.
    template <typename F>
    std::vector<double> field(const std::vector<cn::feeds_result>& by_set, F f) {
        std::vector<double> v;
        for (const cn::feeds_result& res : by_set) {
            v.push_back(f(res));
        }
        return v;
    }


    /// A scene's medians, as the claim gates on them; the canary's one value.
    struct medians {
        double asg;
        double dry;
        double sum;
        double path0;
        double path1;
        double down_rise;
        double down_recover;
        double up_rise;
        double up_recover;
        bool   howled;
    };

    medians median_of(const std::vector<cn::feeds_result>& by_set) {
        bool howled = false;
        for (const cn::feeds_result& res : by_set) {
            howled = howled || res.down.howled || res.up.howled;
        }
        return {cn::median(field(by_set, [](const cn::feeds_result& x) { return x.asg; })),
                cn::median(field(by_set, [](const cn::feeds_result& x) { return x.dry; })),
                cn::median(field(by_set, [](const cn::feeds_result& x) { return x.sum; })),
                cn::median(field(by_set, [](const cn::feeds_result& x) { return x.path0; })),
                cn::median(field(by_set, [](const cn::feeds_result& x) { return x.path1; })),
                cn::median(field(by_set, [](const cn::feeds_result& x) { return x.down.rise; })),
                cn::median(field(by_set, [](const cn::feeds_result& x) { return x.down.recover_s; })),
                cn::median(field(by_set, [](const cn::feeds_result& x) { return x.up.rise; })),
                cn::median(field(by_set, [](const cn::feeds_result& x) { return x.up.recover_s; })),
                howled};
    }


    /// Values and their median, a "[ feeds ]" line.
    void print_values(const char* core, const std::string& room, cn::howl_material material, const char* scene,
                      const char* what, const std::vector<double>& values) {
        std::printf("[ feeds ] %s, %s, %s, %s, %s:", core, room.c_str(), cn::howl_material_name(material), scene, what);
        for (const double v : values) {
            std::printf(" %+.2f", v);
        }
        std::printf("; median %+.2f\n", cn::median(values));
    }


    /// Every value the scenes measured, by room and scene; and the medians, [room][scene].
    std::vector<std::vector<medians>> report(const char* core, const std::vector<cn::feeds_room>& rooms,
                                             cn::howl_material material, const results& r, bool changes) {
        std::vector<std::vector<medians>> m(rooms.size());
        for (std::size_t room = 0; room < rooms.size(); ++room) {
            for (std::size_t scene = 0; scene < scenes().size(); ++scene) {
                const auto&       by_set = r[room][scene];
                const std::string name   = rooms[room].name;
                const char*       sc     = scenes()[scene].name;
                const auto        pr     = [&](const char* what, auto f) {
                    print_values(core, name, material, sc, what, field(by_set, f));
                };
                pr("ASG", [](const cn::feeds_result& x) { return x.asg; });
                pr("ASG, the canceller held at 0", [](const cn::feeds_result& x) { return x.dry; });
                pr("the sum's misalignment", [](const cn::feeds_result& x) { return x.sum; });
                if (scenes()[scene].feeds == 2) {
                    pr("path 0's misalignment", [](const cn::feeds_result& x) { return x.path0; });
                    pr("path 1's misalignment", [](const cn::feeds_result& x) { return x.path1; });
                }
                if (changes) {
                    pr("down: before", [](const cn::feeds_result& x) { return x.down.before; });
                    pr("down: peak", [](const cn::feeds_result& x) { return x.down.peak; });
                    pr("down: after", [](const cn::feeds_result& x) { return x.down.after; });
                    pr("down: rise", [](const cn::feeds_result& x) { return x.down.rise; });
                    pr("down: recovery, s", [](const cn::feeds_result& x) { return x.down.recover_s; });
                    pr("up: before", [](const cn::feeds_result& x) { return x.up.before; });
                    pr("up: peak", [](const cn::feeds_result& x) { return x.up.peak; });
                    pr("up: after", [](const cn::feeds_result& x) { return x.up.after; });
                    pr("up: rise", [](const cn::feeds_result& x) { return x.up.rise; });
                    pr("up: recovery, s", [](const cn::feeds_result& x) { return x.up.recover_s; });
                    std::size_t howls = 0;
                    for (const cn::feeds_result& x : by_set) {
                        howls += (x.down.howled || x.up.howled) ? 1u : 0u;
                    }
                    std::printf("[ feeds ] %s, %s, %s, %s: a mix change howled in %zu of %zu sets\n", core,
                                name.c_str(), cn::howl_material_name(material), sc, howls, by_set.size());
                }
                m[room].push_back(median_of(by_set));
            }
        }
        std::fflush(stdout);
        return m;
    }


    /// The scene's index in this build, or the count where it does not run it (the canary's).
    std::size_t scene_at(const cn::feeds_scene& scene) {
        for (std::size_t i = 0; i < scenes().size(); ++i) {
            if (std::string(scenes()[i].name) == scene.name) {
                return i;
            }
        }
        return scenes().size();
    }

    bool runs(std::size_t scene) {
        return scene < scenes().size();
    }


    /// A mix change's gates: no howl, each rise and recovery within its bound.
    void expect_changes(const medians& m, double rise_db, double recover_s) {
        EXPECT_FALSE(m.howled);
        EXPECT_LE(m.down_rise, rise_db);
        EXPECT_LE(m.up_rise, rise_db);
        EXPECT_LE(m.down_recover, recover_s);
        EXPECT_LE(m.up_recover, recover_s);
    }


    // The Kalman core on speech.
    // @relation(CAT-FEEDBACK-LOOP-018, CAT-FEEDBACK-LOOP-019, CAT-FEEDBACK-LOOP-020, scope=function)
    TEST(feedback_feeds, KalmanOnSpeech) {
        const auto        rooms = make_rooms();
        const auto        m     = report("Kalman", rooms, cn::howl_material::speech,
                                         run_all<catenae::kalman>(rooms, cn::howl_material::speech, true), true);
        const std::size_t one   = scene_at(cn::feeds_one);
        const std::size_t equal = scene_at(cn::feeds_equal);
        const std::size_t apart = scene_at(cn::feeds_apart);
        for (std::size_t room = 0; room < rooms.size(); ++room) {
            SCOPED_TRACE(rooms[room].name);
            const medians& a = m[room][apart];
            EXPECT_GE(a.asg, 18.0);
            EXPECT_GE(a.dry, 2.0);
            EXPECT_LE(a.sum, -6.0);
            EXPECT_LE(a.path0, -6.0);
            EXPECT_LE(a.path1, -6.0);
            expect_changes(a, 10.0, 1.5);
            EXPECT_LE(a.down_rise, 0.5);
            if (runs(one) && runs(equal)) {
                const medians& o = m[room][one];
                const medians& e = m[room][equal];
                EXPECT_GE(o.asg, 18.0);
                EXPECT_GE(e.asg, o.asg - 1.25);
                EXPECT_GE(a.asg, o.asg - 1.0);
                EXPECT_GE(a.dry, o.dry + 1.0);
                EXPECT_LE(e.sum, -8.0);
                EXPECT_GE(e.path0, -4.0);
                EXPECT_GE(e.path1, -4.0);
                expect_changes(o, 10.0, 1.5);
                expect_changes(e, 10.0, 1.5);
                EXPECT_GE(e.down_rise, 1.0);
            }
        }
    }


    // The Kalman core on the held note.
    // @relation(CAT-FEEDBACK-LOOP-018, CAT-FEEDBACK-LOOP-019, scope=function)
    TEST(feedback_feeds, KalmanOnTheHeldNote) {
        const auto        rooms = make_rooms();
        const auto        m     = report("Kalman", rooms, cn::howl_material::voiced,
                                         run_all<catenae::kalman>(rooms, cn::howl_material::voiced, false), false);
        const std::size_t one   = scene_at(cn::feeds_one);
        const std::size_t equal = scene_at(cn::feeds_equal);
        const std::size_t apart = scene_at(cn::feeds_apart);
        for (std::size_t room = 0; room < rooms.size(); ++room) {
            SCOPED_TRACE(rooms[room].name);
            for (const medians& x : m[room]) {
                EXPECT_GE(x.sum, -1.0);
                EXPECT_GE(x.path0, -1.0);
                EXPECT_GE(x.path1, -1.0);
            }
            const medians& a = m[room][apart];
            EXPECT_GE(a.asg, 7.0);
            if (runs(one) && runs(equal)) {
                const medians& o = m[room][one];
                EXPECT_GE(o.asg, 10.0);
                EXPECT_GE(m[room][equal].asg, o.asg - 1.5);
                EXPECT_LT(a.asg, o.asg);
                EXPECT_GE(a.dry, o.dry + 1.0);
            }
        }
    }


    // The Kalman core on music.
    // @relation(CAT-FEEDBACK-LOOP-018, CAT-FEEDBACK-LOOP-019, scope=function)
    TEST(feedback_feeds, KalmanOnMusic) {
        const auto        rooms = make_rooms();
        const auto        m     = report("Kalman", rooms, cn::howl_material::music,
                                         run_all<catenae::kalman>(rooms, cn::howl_material::music, false), false);
        const std::size_t one   = scene_at(cn::feeds_one);
        const std::size_t equal = scene_at(cn::feeds_equal);
        const std::size_t apart = scene_at(cn::feeds_apart);
        for (std::size_t room = 0; room < rooms.size(); ++room) {
            SCOPED_TRACE(rooms[room].name);
            const medians& a = m[room][apart];
            EXPECT_GE(a.asg, 12.0);
            EXPECT_LE(a.path0, -4.0);
            EXPECT_LE(a.path1, -4.0);
            if (runs(one) && runs(equal)) {
                const medians& o = m[room][one];
                const medians& e = m[room][equal];
                EXPECT_GE(o.asg, 18.0);
                EXPECT_GE(e.asg, o.asg - 1.0);
                EXPECT_LE(a.asg, o.asg - 2.0);
                EXPECT_GE(a.dry, o.dry + 1.0);
                EXPECT_LE(o.sum, -6.0);
                EXPECT_LE(e.sum, -6.0);
                EXPECT_GE(e.path0, -4.0);
                EXPECT_GE(e.path1, -4.0);
            }
        }
    }


    // The coupled Kalman core on speech.
    // @relation(CAT-FEEDBACK-LOOP-022, scope=function)
    TEST(feedback_feeds, CoupledOnSpeech) {
        const auto        rooms = make_rooms();
        const auto        m     = report("coupled", rooms, cn::howl_material::speech,
                                         run_all<catenae::coupled_kalman>(rooms, cn::howl_material::speech, true), true);
        const std::size_t one   = scene_at(cn::feeds_one);
        const std::size_t equal = scene_at(cn::feeds_equal);
        const std::size_t apart = scene_at(cn::feeds_apart);
        for (std::size_t room = 0; room < rooms.size(); ++room) {
            SCOPED_TRACE(rooms[room].name);
            const medians& a = m[room][apart];
            EXPECT_GE(a.asg, 18.0);
            EXPECT_LE(a.sum, -6.0);
            EXPECT_LE(a.path0, -5.0);
            EXPECT_LE(a.path1, -5.0);
            expect_changes(a, 10.0, 1.5);
            if (runs(one) && runs(equal)) {
                const medians& o = m[room][one];
                const medians& e = m[room][equal];
                EXPECT_GE(e.asg, o.asg - 1.25);
                EXPECT_GE(a.asg, o.asg - 1.0);
                EXPECT_LE(e.sum, -8.0);
                expect_changes(o, 10.0, 1.5);
                expect_changes(e, 10.0, 1.5);
            }
        }
    }


    // The coupled Kalman core on the held note.
    // @relation(CAT-FEEDBACK-LOOP-022, scope=function)
    TEST(feedback_feeds, CoupledOnTheHeldNote) {
        const auto        rooms = make_rooms();
        const auto        m     = report("coupled", rooms, cn::howl_material::voiced,
                                         run_all<catenae::coupled_kalman>(rooms, cn::howl_material::voiced, false), false);
        const std::size_t one   = scene_at(cn::feeds_one);
        const std::size_t equal = scene_at(cn::feeds_equal);
        const std::size_t apart = scene_at(cn::feeds_apart);
        for (std::size_t room = 0; room < rooms.size(); ++room) {
            SCOPED_TRACE(rooms[room].name);
            const medians& a = m[room][apart];
            EXPECT_GE(a.asg, 12.0);
            if (runs(one) && runs(equal)) {
                const medians& o = m[room][one];
                EXPECT_GE(a.asg, o.asg - 4.0);
                EXPECT_GE(m[room][equal].asg, o.asg - 4.5);
            }
        }
    }


    // The coupled Kalman core on music.
    // @relation(CAT-FEEDBACK-LOOP-022, scope=function)
    TEST(feedback_feeds, CoupledOnMusic) {
        const auto        rooms = make_rooms();
        const auto        m     = report("coupled", rooms, cn::howl_material::music,
                                         run_all<catenae::coupled_kalman>(rooms, cn::howl_material::music, false), false);
        const std::size_t one   = scene_at(cn::feeds_one);
        const std::size_t equal = scene_at(cn::feeds_equal);
        const std::size_t apart = scene_at(cn::feeds_apart);
        for (std::size_t room = 0; room < rooms.size(); ++room) {
            SCOPED_TRACE(rooms[room].name);
            const medians& a = m[room][apart];
            EXPECT_GE(a.asg, 14.0);
            EXPECT_LE(a.path0, -4.0);
            EXPECT_LE(a.path1, -4.0);
            if (runs(one) && runs(equal)) {
                const medians& o = m[room][one];
                const medians& e = m[room][equal];
                EXPECT_GE(e.asg, o.asg - 1.5);
                EXPECT_LE(a.asg, o.asg - 2.0);
                EXPECT_LE(e.sum, -6.0);
            }
        }
    }


    // The NLMS core on speech.
    // @relation(CAT-FEEDBACK-LOOP-021, scope=function)
    TEST(feedback_feeds, NlmsOnSpeech) {
        const auto        rooms = make_rooms();
        const auto        m     = report("NLMS", rooms, cn::howl_material::speech,
                                         run_all<catenae::nlms>(rooms, cn::howl_material::speech, true), true);
        const std::size_t one   = scene_at(cn::feeds_one);
        const std::size_t apart = scene_at(cn::feeds_apart);
        for (std::size_t room = 0; room < rooms.size(); ++room) {
            SCOPED_TRACE(rooms[room].name);
            for (const medians& x : m[room]) {
                EXPECT_GE(x.asg, 12.0);
                EXPECT_GE(x.sum, -3.0);
                EXPECT_GE(x.path0, -3.0);
                EXPECT_GE(x.path1, -3.0);
                expect_changes(x, 5.0, 0.5);
            }
            if (runs(one)) {
                EXPECT_LE(m[room][apart].asg, m[room][one].asg - 1.5);
            }
        }
    }


    // The NLMS core on the held note.
    // @relation(CAT-FEEDBACK-LOOP-021, scope=function)
    TEST(feedback_feeds, NlmsOnTheHeldNote) {
        const auto rooms = make_rooms();
        const auto m     = report("NLMS", rooms, cn::howl_material::voiced,
                                  run_all<catenae::nlms>(rooms, cn::howl_material::voiced, false), false);
        for (std::size_t room = 0; room < rooms.size(); ++room) {
            SCOPED_TRACE(rooms[room].name);
            for (const medians& x : m[room]) {
                EXPECT_GE(x.asg, 4.0);
                EXPECT_GE(x.sum, -1.0);
                EXPECT_GE(x.path0, -1.0);
                EXPECT_GE(x.path1, -1.0);
            }
        }
    }


    // The NLMS core on music.
    // @relation(CAT-FEEDBACK-LOOP-021, scope=function)
    TEST(feedback_feeds, NlmsOnMusic) {
        const auto        rooms = make_rooms();
        const auto        m     = report("NLMS", rooms, cn::howl_material::music,
                                         run_all<catenae::nlms>(rooms, cn::howl_material::music, false), false);
        const std::size_t one   = scene_at(cn::feeds_one);
        const std::size_t apart = scene_at(cn::feeds_apart);
        for (std::size_t room = 0; room < rooms.size(); ++room) {
            SCOPED_TRACE(rooms[room].name);
            for (const medians& x : m[room]) {
                EXPECT_GE(x.asg, 5.0);
                EXPECT_GE(x.sum, -6.0);
                EXPECT_GE(x.path0, -6.0);
                EXPECT_GE(x.path1, -6.0);
            }
            if (runs(one)) {
                EXPECT_LE(m[room][apart].asg, m[room][one].asg - 4.0);
            }
        }
    }

} // namespace

#endif
