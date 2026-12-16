// The joint update's measurement against the design's 7.7: the several-feeds loop of
// tests/support/cancellers/feeds_loop.h, the Kalman core (or, under CATENAE_EXPLORE_CORE_NLMS, the
// NLMS core, its normalizer summed, each reference's own or coupled, smoothed or floored) behind
// the speech prewhitening at 48 kHz, hop 64 and 16 partitions, in both rooms, on the three
// materials and the three scenes (one feed, two alike at +2 Hz, two apart at +2 and -2 Hz), over
// the claim's five seed sets, as tests/test_feedback_feeds.cpp runs it. Built by run.sh against the
// library as it is (the diagonal form) and against joint.patch's copy (the joint form and its
// variants); it prints each value and each median as that test does, a "[ joint ]" line, and the
// covariances that passed the product of their two variances. Throwaway evidence: nothing in the
// library builds on it.
//
// Copyright 2026 Timothy Place
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/feeds_loop.h"

namespace cn = catenae_test::cancellers;

namespace {

#if defined(CATENAE_EXPLORE_CORE_NLMS) && defined(CATENAE_EXPLORE_NLMS_COUPLED) && defined(CATENAE_EXPLORE_NLMS_FLOORED)
    constexpr const char* k_arm = "nlms, coupled, floored";
#elif defined(CATENAE_EXPLORE_CORE_NLMS) && defined(CATENAE_EXPLORE_NLMS_COUPLED) && defined(CATENAE_EXPLORE_NLMS_SMOOTHED)
    constexpr const char* k_arm = "nlms, coupled, smoothed";
#elif defined(CATENAE_EXPLORE_CORE_NLMS) && defined(CATENAE_EXPLORE_NLMS_OWN) && defined(CATENAE_EXPLORE_NLMS_SMOOTHED)
    constexpr const char* k_arm = "nlms, own power, smoothed";
#elif defined(CATENAE_EXPLORE_CORE_NLMS) && defined(CATENAE_EXPLORE_NLMS_COUPLED)
    constexpr const char* k_arm = "nlms, coupled";
#elif defined(CATENAE_EXPLORE_CORE_NLMS) && defined(CATENAE_EXPLORE_NLMS_OWN)
    constexpr const char* k_arm = "nlms, own power";
#elif defined(CATENAE_EXPLORE_CORE_NLMS)
    constexpr const char* k_arm = "nlms";
#elif defined(CATENAE_EXPLORE_JOINT_FULL_PROCESS)
    constexpr const char* k_arm = "joint, full process noise";
#elif defined(CATENAE_EXPLORE_JOINT_CLAMP)
    constexpr const char* k_arm = "joint, clamped";
#elif defined(CATENAE_EXPLORE_JOINT)
    constexpr const char* k_arm = "joint";
#else
    constexpr const char* k_arm = "diagonal";
#endif

#if defined(CATENAE_EXPLORE_CORE_NLMS)
    using core_t = catenae::nlms;
#else
    using core_t = catenae::kalman;
#endif

    const std::vector<cn::feeds_scene> k_scenes{cn::feeds_one, cn::feeds_equal, cn::feeds_apart};

    template <typename F>
    void for_each_job(std::size_t n, F f) {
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
    }

    void print(const std::string& room, cn::howl_material material, const char* scene, const char* what,
               const std::vector<cn::feeds_result>& by_set, double (*f)(const cn::feeds_result&)) {
        std::vector<double> v;
        for (const cn::feeds_result& r : by_set) {
            v.push_back(f(r));
        }
        std::printf("[ joint ] %s, %s, %s, %s, %s:", k_arm, room.c_str(), cn::howl_material_name(material), scene,
                    what);
        for (const double x : v) {
            std::printf(" %+.2f", x);
        }
        std::printf("; median %+.2f\n", cn::median(v));
    }

    void run(cn::howl_material material, bool changes) {
        std::vector<cn::feeds_room> rooms{cn::make_feeds_room("cabin"), cn::make_feeds_room("mt5+mt9")};
        const std::size_t           sets = cn::claim_seed_sets;
        std::vector<std::vector<std::vector<cn::feeds_result>>> r(
            rooms.size(), std::vector<std::vector<cn::feeds_result>>(k_scenes.size(), std::vector<cn::feeds_result>(sets)));
        for_each_job(rooms.size() * k_scenes.size() * sets, [&](std::size_t job) {
            const std::size_t set   = job % sets;
            const std::size_t scene = (job / sets) % k_scenes.size();
            const std::size_t room  = job / (sets * k_scenes.size());
            r[room][scene][set]     = cn::feeds_run<core_t>(
                rooms[room], k_scenes[scene], material, cn::seed_in_set(7, static_cast<unsigned>(set)), changes);
        });
        for (std::size_t room = 0; room < rooms.size(); ++room) {
            for (std::size_t scene = 0; scene < k_scenes.size(); ++scene) {
                const auto& by  = r[room][scene];
                const auto& nm  = rooms[room].name;
                const char* sc  = k_scenes[scene].name;
                print(nm, material, sc, "ASG", by, [](const cn::feeds_result& x) { return x.asg; });
                print(nm, material, sc, "ASG, held at 0", by, [](const cn::feeds_result& x) { return x.dry; });
                print(nm, material, sc, "sum", by, [](const cn::feeds_result& x) { return x.sum; });
                if (k_scenes[scene].feeds == 2) {
                    print(nm, material, sc, "path 0", by, [](const cn::feeds_result& x) { return x.path0; });
                    print(nm, material, sc, "path 1", by, [](const cn::feeds_result& x) { return x.path1; });
                }
                if (changes) {
                    print(nm, material, sc, "down: rise", by, [](const cn::feeds_result& x) { return x.down.rise; });
                    print(nm, material, sc, "down: recovery, s", by,
                          [](const cn::feeds_result& x) { return x.down.recover_s; });
                    print(nm, material, sc, "up: rise", by, [](const cn::feeds_result& x) { return x.up.rise; });
                    print(nm, material, sc, "up: recovery, s", by,
                          [](const cn::feeds_result& x) { return x.up.recover_s; });
                    std::size_t howls = 0;
                    for (const cn::feeds_result& x : by) {
                        howls += (x.down.howled || x.up.howled) ? 1u : 0u;
                    }
                    std::printf("[ joint ] %s, %s, %s, %s: a mix change howled in %zu of %zu sets\n", k_arm,
                                nm.c_str(), cn::howl_material_name(material), sc, howls, by.size());
                }
            }
        }
#if defined(CATENAE_EXPLORE_JOINT_CHECKS)
        std::printf("[ joint ] %s, %s: covariances past the product of their variances: %llu of %llu\n", k_arm,
                    cn::howl_material_name(material), catenae::detail::joint_breaks.exchange(0),
                    catenae::detail::joint_checks.exchange(0));
#endif
        std::fflush(stdout);
    }

    TEST(joint, Speech) {
        run(cn::howl_material::speech, true);
    }

    TEST(joint, Music) {
        run(cn::howl_material::music, false);
    }

    TEST(joint, HeldNote) {
        run(cn::howl_material::voiced, false);
    }

} // namespace
