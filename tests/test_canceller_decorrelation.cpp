/// @file test_canceller_decorrelation.cpp
/// @brief A frequency shift in the loop's forward path: the held note in the cabin behind the
/// library's shifter, MuTap's karaoke rows.
//
// Copyright 2026 Timothy Place
//
// MuTap's tests/test_afc_decorrelation.cpp at c6ce7a7 (NOTICE.md), over the plate's rig's karaoke
// loop and protocol (reverb_rig.h): the canceller, the speech cascade and the Kalman core or MuTap's
// naive core (its `partitioned_fdaf` at its defaults, no prewhitening), converges in the loop for
// 1500 hops at the exact limit less 6 dB, and its stable gain is bisected to 0.5 dB on a second seed
// of the held note, the dry open loop bisected on the same probe; ASG is the one less the other. The
// forward path is the residual at the gain K and then the library's `frequency_shifter`, where
// MuTap's loop shifted with its harness's shifter, Niemitalo's allpass pair under an exact ramp; at
// 0 Hz the library's shifter is a copy, so the plain rows run the same loop. Its group delay adds to
// the loop's, as MuTap's did. MuTap's two rows of its shifter alone, ShifterIsSingleSideband and
// ShifterGroupDelayIsFrequencyDependent, measure its harness's pair; the library's shifter is
// measured by its own battery (test_frequency_shifter.cpp).
//
// The rows are runaway limits, not what an ear objects to, and every held-note shift row is a worst
// case for the shift, a periodic note whose partials recirculate through the shifter. Built with
// CATENAE_TEST_CLAIMS, in `catenae_tests_feedback_claims`, a claim runs MuTap's row over its five
// seed sets (2, 22, 42, 62 and 82) on up to four threads and gates as MuTap's does; built without it,
// in `catenae_tests_feedback`, its canary runs set 2 alone, a long check on the hosted legs. MuTap's
// rows that its sweep alone runs (the backing track, the naive core at S1 and S3, the other rooms)
// are not carried.

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <vector>

#if defined(CATENAE_TEST_CLAIMS)
#include <algorithm>
#include <atomic>
#include <thread>
#endif

#include <gtest/gtest.h>

#include "cancellers/reverb_rig.h"
#include "catenae/frequency_shifter.h"
#include "catenae/mix.h"

#if CATENAE_TEST_CANCELLER_CLAIMS || (CATENAE_TEST_CANCELLER_LONG && !defined(CATENAE_TEST_EMULATED))

namespace {

    namespace cn = catenae_test::cancellers;

    /// The branch's original round trip, 2.7 ms, MuTap's regression row; and S1, 10 ms.
    constexpr std::size_t round_trip_low = 128;
    constexpr std::size_t round_trip_s1  = cn::reverb_s1;

    /// The seed sets: the claim's five, the canary's first.
    constexpr unsigned sets = CATENAE_TEST_CANCELLER_CLAIMS ? cn::claim_seed_sets : 1u;


    /// The forward path: the residual at the gain K, then the library's shifter of `shift_hz`.
    auto shift_forward(double gain_db, double shift_hz) {
        const double k = std::pow(10.0, gain_db / 20.0);
        return catenae::mix<double, 3, 1>{{0.0, k, 0.0}, 0} | cn::shifter_at<double>(cn::reverb_rate, shift_hz);
    }


    /// Which canceller a row runs.
    enum class core {
        kalman, ///< the speech cascade and the Kalman core
        naive   ///< MuTap's partitioned_fdaf, no prewhitening
    };


    /// A row: its round trip, canceller, shift, probe and the bracket of its bisection over the exact
    /// limit, MuTap's.
    struct row {
        std::size_t round_trip;
        core        engine;
        double      shift_hz;
        double      probe_s;
        double      lo;
        double      hi;
    };


    /// The held note's two seeds for a seed: the convergence's and the probe's of `probe_s`.
    struct material {
        std::vector<double> conv;
        std::vector<double> probe;
    };

    material held(unsigned seed, double probe_s) {
        const auto hops = static_cast<std::size_t>(probe_s * cn::reverb_rate / static_cast<double>(cn::reverb_hop));
        return {cn::voiced_near_end<double>(1500 * cn::reverb_hop, seed, 160),
                cn::voiced_near_end<double>(hops * cn::reverb_hop, seed + 10, 160)};
    }


    /// The dry open loop's stable gain on `v`, bisected between 10 dB under the exact limit and 10 over.
    double open_db(const std::vector<double>& path, std::size_t round_trip, const std::vector<double>& v) {
        const double exact = cn::exact_msg_db(path, round_trip);
        return cn::bisected_db(
            [&](double k) {
                return cn::plate_loop_howls(
                    cn::make_karaoke_loop_around<double>(round_trip, false, shift_forward(k, 0.0)), path, round_trip, v,
                    nullptr);
            },
            exact - 10.0, exact + 10.0);
    }


    /// A row's stable gain at `seed`.
    double chain_db(const row& r, const std::vector<double>& path, unsigned seed) {
        const double   exact = cn::exact_msg_db(path, r.round_trip);
        const material m     = held(seed, r.probe_s);
        if (r.engine == core::naive) {
            return cn::converged_gain_db(
                [&](bool closed, double k) {
                    return cn::make_karaoke_loop_around<double>(r.round_trip, closed, shift_forward(k, r.shift_hz),
                                                                cn::naive_karaoke<double>());
                },
                path, r.round_trip, exact, m.conv, m.probe, r.lo, r.hi);
        }
        return cn::converged_gain_db(
            [&](bool closed, double k) {
                return cn::make_karaoke_loop_around<double>(r.round_trip, closed, shift_forward(k, r.shift_hz));
            },
            path, r.round_trip, exact, m.conv, m.probe, r.lo, r.hi);
    }


    /// Whether the Kalman row `r`, converged at `seed`, howls over its probe at the gain `gain_db`:
    /// one probe where a direction is all a claim asks.
    bool howls_at(const row& r, const std::vector<double>& path, unsigned seed, double gain_db) {
        using loop   = decltype(cn::make_karaoke_loop_around<double>(r.round_trip, true, shift_forward(0.0, 0.0)));
        using driver = cn::loop_driver<loop>;
        const double   exact = cn::exact_msg_db(path, r.round_trip);
        const material m     = held(seed, r.probe_s);
        driver conv(cn::make_karaoke_loop_around<double>(r.round_trip, true, shift_forward(exact - 6.0, r.shift_hz)),
                    path, r.round_trip, 1500);
        for (std::size_t blk = 0; blk < 1500; ++blk) {
            static_cast<void>(conv.step(m.conv.data() + blk * cn::reverb_hop));
        }
        const auto start = std::make_unique<typename driver::canceller_state>(conv.canceller());
        return cn::plate_loop_howls(
            cn::make_karaoke_loop_around<double>(r.round_trip, true, shift_forward(gain_db, r.shift_hz)), path,
            r.round_trip, m.probe, start.get());
    }


    /// f of each seed set: the claim's on up to four threads, the canary's one on this thread.
    template <typename F>
    void for_each_set(F f) {
#if CATENAE_TEST_CANCELLER_CLAIMS
        const unsigned           hardware = std::thread::hardware_concurrency();
        const unsigned           workers  = std::min(sets, std::min(4u, hardware > 0 ? hardware : 1u));
        std::atomic<unsigned>    next{0};
        std::vector<std::thread> pool;
        for (unsigned w = 0; w < workers; ++w) {
            pool.emplace_back([&] {
                for (unsigned set = next++; set < sets; set = next++) {
                    f(set);
                }
            });
        }
        for (std::thread& t : pool) {
            t.join();
        }
#else
        for (unsigned set = 0; set < sets; ++set) {
            f(set);
        }
#endif
    }


    /// Values and their median, a "[ decorrelation ]" line.
    void print_row(const char* what, const std::vector<double>& values) {
        std::printf("[ decorrelation ] cabin, held, %s:", what);
        for (const double v : values) {
            std::printf(" %+.2f", v);
        }
        std::printf("; median %+.2f\n", cn::median(values));
    }


    /// a - b, by seed set.
    std::vector<double> less(const std::vector<double>& a, const std::vector<double>& b) {
        std::vector<double> d(a.size());
        for (std::size_t i = 0; i < a.size(); ++i) {
            d[i] = a[i] - b[i];
        }
        return d;
    }


    // MuTap's AfcDecorrelation.LowLatencyRowShiftRescuesTheHeldNote, at the branch's 2.7 ms: the
    // canceller alone holds no useful gain on a held note there, a shift of 5 Hz rescues it, and
    // behind the same shift the naive core fails, so a shift does not stand in for prewhitening.
    // Probes of 5 s, the naive core's of 10 s. MuTap's comment quotes an ASG of -2.00, +3.50, -3.00,
    // +6.00 and -1.50 dB alone (median -1.50), from another host; its code at c6ce7a7 gives here
    // -2.00, -2.50, -1.50, +0.00 and -2.00 (median -2.00), and behind its own shifter +13.50, +14.00,
    // +12.50, +12.50 and +15.50 (median +13.50), the shift less the canceller alone a median of
    // +15.50 and the Kalman less the naive +27.50 (its comment's +28.50). The claim, its pitch
    // searched by transform, measures the canceller alone at +3.00, +1.00, -1.00, -2.00 and -2.00
    // (median -1.00), and behind the library's shifter +14.50, +12.50, +12.50, +10.50 and +15.00
    // (median +12.50), the shift less the canceller alone +12.50 and the Kalman less the naive
    // +27.50. The claim's gates are MuTap's: a median ASG under 4 dB alone and over 9 behind the
    // shift, the shift's median gain over the canceller's alone over 8 and the Kalman's over the
    // naive's over 15. The canary, set 2, gates the same on its one value: +3.00, +14.50, +11.50 and
    // +29.50.
    // @relation(CAT-FEEDBACK-LOOP-015, scope=function)
    TEST(canceller_decorrelation, LowLatencyRowShiftRescuesTheHeldNote) {
        const auto          path = cn::reverb_room("cabin");
        const row           plain{round_trip_low, core::kalman, 0.0, 5.0, -6.0, 10.0};
        const row           shift{round_trip_low, core::kalman, 5.0, 5.0, 8.0, 16.0};
        const row           naive{round_trip_low, core::naive, 5.0, 10.0, -15.0, 10.0};
        std::vector<double> open(sets);
        std::vector<double> alone(sets);
        std::vector<double> shifted(sets);
        std::vector<double> kalman(sets);
        std::vector<double> naive_chain(sets);
        for_each_set([&](unsigned set) {
            const unsigned seed = cn::seed_in_set(2, set);
            open[set]           = open_db(path, round_trip_low, held(seed, 5.0).probe);
            alone[set]          = chain_db(plain, path, seed) - open[set];
            kalman[set]         = chain_db(shift, path, seed);
            shifted[set]        = kalman[set] - open[set];
            naive_chain[set]    = chain_db(naive, path, seed);
        });
        const std::vector<double> gain_by_shift = less(shifted, alone);
        const std::vector<double> over_naive    = less(kalman, naive_chain);
        print_row("2.7 ms, the canceller alone, ASG", alone);
        print_row("2.7 ms, behind a shift of 5 Hz, ASG", shifted);
        print_row("2.7 ms, the shift less the canceller alone", gain_by_shift);
        print_row("2.7 ms, the Kalman core less the naive behind the shift", over_naive);
        EXPECT_LT(cn::median(alone), 4.0);
        EXPECT_GT(cn::median(shifted), 9.0);
        EXPECT_GT(cn::median(gain_by_shift), 8.0);
        EXPECT_GT(cn::median(over_naive), 15.0);
    }


    // MuTap's AfcDecorrelation.HeldNoteAtS1RunawayLimits, at 10 ms: the canceller alone holds the
    // held note, probes of 5 s, and a shift of 5 Hz raises the runaway limit, gated as a direction:
    // each set's shifted loop, converged, probed once for 20 s at that set's limit alone + 3 dB. MuTap
    // measured an ASG alone of +7.50, +14.00, +11.50, +12.00 and +10.50 dB (median +11.50) and the
    // shifted loop stable in 5 of 5; its gates are a median over 8 dB and 3 of 5 stable, the claim's.
    // The claim measured the canceller alone at MuTap's values to the digit, and behind the library's
    // shifter its loop stable in 4 of 5, the set 22 running away. The canary, set 2, gates its ASG
    // over 4 dB, +7.50 there, and its shifted loop stable.
    // @relation(CAT-FEEDBACK-LOOP-015, scope=function)
    TEST(canceller_decorrelation, HeldNoteAtS1RunawayLimits) {
        const auto          path = cn::reverb_room("cabin");
        const row           plain{round_trip_s1, core::kalman, 0.0, 5.0, 4.0, 20.0};
        const row           shift{round_trip_s1, core::kalman, 5.0, 20.0, 0.0, 0.0};
        std::vector<double> alone(sets);
        std::vector<double> stable(sets);
        for_each_set([&](unsigned set) {
            const unsigned seed = cn::seed_in_set(2, set);
            const double   open = open_db(path, round_trip_s1, held(seed, 5.0).probe);
            const double   lim  = chain_db(plain, path, seed);
            alone[set]          = lim - open;
            stable[set]         = howls_at(shift, path, seed, lim + 3.0) ? 0.0 : 1.0;
        });
        print_row("S1, the canceller alone, ASG", alone);
        print_row("S1, behind a shift of 5 Hz at the limit alone + 3 dB, stable", stable);
        double count = 0.0;
        for (const double s : stable) {
            count += s;
        }
#if CATENAE_TEST_CANCELLER_CLAIMS
        EXPECT_GT(cn::median(alone), 8.0);
        EXPECT_GE(count, 3.0);
#else
        EXPECT_GT(cn::median(alone), 4.0);
        EXPECT_GE(count, 1.0);
#endif
    }

} // namespace

#endif
