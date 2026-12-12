/// @file test_howl_guard.cpp
/// @brief The howl guard (include/catenae/howl_guard.h) driven a hop at a time through its state:
/// arming and the declaration, a trip's duck and its ramps, the release and the re-arm, the lost
/// verdict, strikes and the latch, the cap, a restart and the watchdog, several microphones, the
/// soundcheck, the guard inside a canceller, and its design's refusals.
//
// Copyright 2026 Timothy Place
//
// MuTap's tests/test_howl_guard.cpp at c6ce7a7 (NOTICE.md): its driver (its LCG's noise at -60 dB,
// a 1 kHz tone at amplitude 2 over the ceiling or at a level the test sets, and a verdict ok giving
// A' 1e-3 and D 0.5, not ok 0.1 and 1) and its times in ticks at the defaults, a tick a hop of 64
// frames at 48 kHz, 750 a second. Each expectation is a time in ticks or a gain the policy defines,
// not a measured number, and each test's is MuTap's, through catenae's interface: the guard's state
// is the caller's, a policy is a guard made again over the same state, the soundcheck's thresholds
// are written back by `with_thresholds()`, MuTap's chain hook is a guarded canceller, a refusal is
// `from_spec()`'s status or `from_table()`'s check, and the detector is the library's,
// `howl_detector<S, 1>`, which decides as MuTap's does on MuTap's signals. The guard compares D and A' with its
// thresholds as power ratios where MuTap compared their decibels, and steps its ramps through catenae's own exp2, so a
// tick or a gain could move; none did here, and the gains it lands on exactly are its own amplitudes, which a test
// compares with MuTap's within 1e-5.

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/battery.h"
#include "cancellers/loop_battery.h"
#include "catenae/canceller.h"
#include "catenae/howl_guard.h"
#include "catenae_test/check_trap.h"

namespace {

    using catenae::howl_guard_mode;
    using catenae::status;

    constexpr std::size_t k_hop = 64;
    constexpr double      k_fs  = 48000.0;
    constexpr double      k_pi  = 3.14159265358979323846;

    // The policy's times in ticks at the defaults, 750 ticks a second.
    constexpr long k_release = 1125; ///< release_hold 1.5 s
    constexpr long k_trip    = 225;  ///< trip_hold 0.3 s
    constexpr long k_quiet   = 750;  ///< quiet 1 s
    constexpr long k_timeout = 7500; ///< arming_timeout 10 s
    constexpr long k_rearm   = 3750; ///< rearm_timeout 5 s
    constexpr long k_ramp_up = 150;  ///< release_ramp 0.2 s, 9600 frames
    constexpr long k_probate = 7500; ///< probation 10 s
    constexpr long k_window  = 42;   ///< attack and 50 ms, 41.25 ticks, rounded up

    /// MuTap's noise in [-1, 1): a 64-bit LCG, the same stream on every target.
    class lcg_noise {
      public:
        lcg_noise() = default;

        explicit lcg_noise(std::uint64_t seed)
        : m_state(seed) {}

        double next() {
            m_state = m_state * 6364136223846793005ULL + 1442695040888963407ULL;
            return static_cast<double>(m_state >> 11u) * (1.0 / 4503599627370496.0) - 1.0;
        }

      private:
        std::uint64_t m_state = 7;
    };


    /// What a microphone's residual carries on one tick.
    enum class sig {
        quiet, ///< MuTap's noise at -60 dB re 1
        loud,  ///< a 1 kHz tone at amplitude 2, +3 dB re 1, over the default ceiling of -6 dB
        tone   ///< the same tone at the driver's `tone_amp`
    };


    template <typename S, std::size_t Mics = 1>
    using guard_of = catenae::howl_guard<S, Mics>;

    template <typename S>
    using spec_of = typename guard_of<S>::spec_type;

    template <typename S>
    using policy_of = catenae::howl_guard_policy<S>;


    /// The guard of `spec` at 48 kHz and hops of 64.
    template <typename S, std::size_t Mics = 1>
    guard_of<S, Mics> made(const spec_of<S>& spec = spec_of<S>::defaults()) {
        const auto g = guard_of<S, Mics>::from_spec(spec, static_cast<S>(k_fs), k_hop);
        EXPECT_TRUE(g.has_value()) << "the guard's from_spec() refused a spec the test means to run";
        return g.value();
    }


    /// The defaults with this policy.
    template <typename S>
    spec_of<S> with(const policy_of<S>& policy) {
        return spec_of<S>::defaults().with_policy(policy);
    }


    /// The defaults with the host's cap at `cap_db`.
    template <typename S>
    spec_of<S> capped(double cap_db) {
        return with<S>(policy_of<S>::defaults().with_capped(true).with_cap_db(static_cast<S>(cap_db)));
    }


    /// Amplitude of `db` as MuTap's test computes it, pow in the sample's type.
    template <typename S>
    S db_to_lin(double db) {
        return std::pow(S(10), static_cast<S>(db) / S(20));
    }


    /// Drives a guard hop by hop: per microphone a residual and a verdict, through its state.
    template <typename S, std::size_t Mics = 1>
    class driver {
      public:
        using guard = guard_of<S, Mics>;
        using state = typename guard::template state<k_hop>;

        explicit driver(const guard& g)
        : m_guard(g)
        , m_state(std::make_unique<state>()) {
            for (std::size_t m = 0; m < Mics; ++m) {
                m_noise[m] = lcg_noise(7 + m);
            }
            m_guard.reset(*m_state);
        }

        /// One tick of every microphone: `kinds[m]`, `ok[m]`, A' `a_override` where it is given.
        void tick(const std::array<sig, Mics>& kinds, const std::array<bool, Mics>& ok, double a_override = -1.0) {
            for (std::size_t m = 0; m < Mics; ++m) {
                fill(m, kinds[m]);
                const S a = a_override >= 0.0 ? static_cast<S>(a_override) : (ok[m] ? S(1e-3) : S(0.1)); // -30, -10 dB
                const S d = ok[m] ? S(0.5) : S(1);                                                       // -3.01, 0 dB
                m_guard.analyze(*m_state, m, m_x.data(), 1, a, d);
            }
            m_guard.update(*m_state);
            ++ticks;
        }

        /// One tick of a guard of one microphone.
        void tick1(sig kind, bool ok) {
            tick({kind}, {ok});
        }

        /// One tick of the guard's first microphone with this residual and these statistics.
        void tick_with(const std::array<S, k_hop>& residual, S a, S d) {
            m_guard.analyze(*m_state, 0, residual.data(), 1, a, d);
            m_guard.update(*m_state);
            ++ticks;
        }

        /// One quiet tick of a guard of one microphone, D and A' given in decibels.
        void tick_db(double d_db, double a_db) {
            fill(0, sig::quiet);
            m_guard.analyze(*m_state, 0, m_x.data(), 1, static_cast<S>(std::pow(10.0, a_db / 10.0)),
                            static_cast<S>(std::pow(10.0, d_db / 10.0)));
            m_guard.update(*m_state);
            ++ticks;
        }

        /// n ticks of the same input on a guard of one microphone. @return the first tick of them,
        /// counted from 0, at which its mode became `until`, or -1.
        long run1(long n, sig kind, bool ok, std::optional<howl_guard_mode> until = std::nullopt) {
            for (long i = 0; i < n; ++i) {
                tick1(kind, ok);
                if (until.has_value() && mode() == *until) {
                    return i;
                }
            }
            return -1;
        }

        typename guard::reading_type reading(std::size_t m = 0) const {
            return guard::reading(*m_state, m);
        }

        howl_guard_mode mode(std::size_t m = 0) const {
            return reading(m).mode;
        }

        S gain_db(std::size_t m = 0) const {
            return reading(m).gain_db;
        }

        /// Microphone m's gains of the last hop.
        const S* gains(std::size_t m = 0) const {
            return guard::gains(*m_state, m);
        }

        const guard& configuration() const {
            return m_guard;
        }

        /// A new guard over the same state, between ticks, as a design is set.
        void set(const guard& g) {
            m_guard = g;
        }

        state& current() {
            return *m_state;
        }

        void reset() {
            m_guard.reset(*m_state);
        }

        long   ticks    = 0;
        double tone_amp = 2.0;

      private:
        void fill(std::size_t m, sig kind) {
            const double w = 2.0 * k_pi * 1000.0 / k_fs;
            for (std::size_t i = 0; i < k_hop; ++i) {
                double x = 1e-3 * m_noise[m].next();
                if (kind != sig::quiet) {
                    x = (kind == sig::loud ? 2.0 : tone_amp) * std::sin(m_phase[m]);
                }
                m_phase[m] += w;
                m_x[i] = static_cast<S>(x);
            }
        }

        guard                       m_guard;
        std::unique_ptr<state>      m_state;
        std::array<lcg_noise, Mics> m_noise{};
        std::array<double, Mics>    m_phase{};
        std::array<S, k_hop>        m_x{};
    };


    /// A fresh guard of one microphone driven to open (ok, quiet) and through its ramp; with
    /// `past_probation`, through probation too.
    template <typename S>
    void open_it(driver<S>& d, bool past_probation) {
        ASSERT_EQ(d.run1(k_release + 10, sig::quiet, true, howl_guard_mode::open), k_release - 1);
        d.run1(k_ramp_up, sig::quiet, true);
        if (past_probation) {
            d.run1(k_probate, sig::quiet, true);
        }
        ASSERT_EQ(d.mode(), howl_guard_mode::open);
        ASSERT_EQ(d.gain_db(), S(0));
    }


    template <typename T>
    class howl_guard_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(howl_guard_formats, formats, ); // the empty name generator: Clang asks for it

    // ---------------------------------------------------------------------------------- the modes

    // From reset the guard is arming at minus arming_duck_db, exactly, and declares, opening, on the
    // tick the verdict has been ok for the release hold with the detector quiet; the gain then ramps
    // to 0 dB linearly in decibels over the release ramp and lands on exactly 1.
    // @relation(CAT-HOWL-GUARD-002, CAT-HOWL-GUARD-003, scope=function)
    TYPED_TEST(howl_guard_formats, ArmsThenDeclaresAfterTheReleaseHold) {
        using sample = TypeParam;
        driver<sample> d(made<sample>());
        EXPECT_EQ(d.mode(), howl_guard_mode::arming);
        EXPECT_EQ(d.gain_db(), sample(-30));
        EXPECT_EQ(d.gains()[0], catenae::detail::guard_amplitude(sample(-30)));
        EXPECT_NEAR(static_cast<double>(d.gains()[0]), static_cast<double>(db_to_lin<sample>(-30.0)), 1e-5 * 0.0316);
        // ok, but not yet held: arming
        EXPECT_EQ(d.run1(k_release - 1, sig::quiet, true, howl_guard_mode::open), -1);
        d.tick1(sig::quiet, true);
        ASSERT_EQ(d.mode(), howl_guard_mode::open);
        EXPECT_TRUE(d.reading().declared);
        // the hop it opens on carries the first 64 of the ramp's 9600 steps
        double worst = 0.0;
        for (std::size_t i = 0; i < k_hop; ++i) {
            const double want = std::pow(10.0, (-30.0 + 30.0 * static_cast<double>(i + 1) / 9600.0) / 20.0);
            EXPECT_NEAR(static_cast<double>(d.gains()[i]), want, want * 1e-5) << i;
            worst = std::max(worst, std::fabs(static_cast<double>(d.gains()[i]) / want - 1.0));
        }
        std::printf("[ howl guard ] the ramp's first hop against MuTap's pow: %.2e at worst, relative\n", worst);
        d.run1(k_ramp_up / 2 - 1, sig::quiet, true);
        EXPECT_NEAR(static_cast<double>(d.gain_db()), -15.0, 1e-3);
        d.run1(k_ramp_up / 2 - 1, sig::quiet, true);
        EXPECT_LT(d.gain_db(), sample(0));
        d.tick1(sig::quiet, true);
        EXPECT_EQ(d.gain_db(), sample(0));
        EXPECT_EQ(d.gains()[k_hop - 1], sample(1));
        d.tick1(sig::quiet, true);
        for (std::size_t i = 0; i < k_hop; ++i) {
            EXPECT_EQ(d.gains()[i], sample(1)) << i;
        }
    }

    // A level catch's trip (one hop over the ceiling) ducks on the same tick; the gain ramps down
    // duck_db over the attack (240 frames, 3.75 hops) and lands on exactly -20 dB. Outside
    // probation it is not a strike.
    // @relation(CAT-HOWL-GUARD-003, scope=function)
    TYPED_TEST(howl_guard_formats, CeilingTripDucksAndTheAttackLandsExactly) {
        using sample = TypeParam;
        driver<sample> d(made<sample>());
        open_it(d, true);
        d.tick1(sig::loud, true);
        EXPECT_TRUE(d.reading().tripped);
        EXPECT_EQ(d.mode(), howl_guard_mode::ducked);
        EXPECT_EQ(d.reading().strikes, 0u);
        d.run1(2, sig::quiet, true);
        EXPECT_GT(d.gain_db(), sample(-20));
        d.tick1(sig::quiet, true);
        EXPECT_EQ(d.gain_db(), sample(-20));
        const sample landed = catenae::detail::guard_amplitude(sample(-20));
        EXPECT_EQ(d.gains()[47], landed);
        EXPECT_EQ(d.gains()[k_hop - 1], landed);
        EXPECT_NEAR(static_cast<double>(landed), static_cast<double>(db_to_lin<sample>(-20.0)), 1e-6);
        std::printf("[ howl guard ] -20 dB lands on %.9g, MuTap's pow on %.9g\n", static_cast<double>(landed),
                    static_cast<double>(db_to_lin<sample>(-20.0)));
    }

    // The walk's release: ducked releases on the tick the verdict has been ok for the release hold
    // since the duck and the detector quiet for the quiet time; a trip starts the hold again. Then
    // releasing ramps back and opens.
    // @relation(CAT-HOWL-GUARD-004, scope=function)
    TYPED_TEST(howl_guard_formats, WalkReleaseNeedsTheHoldAndQuiet) {
        using sample = TypeParam;
        driver<sample> d(made<sample>());
        open_it(d, true);
        d.tick1(sig::loud, true);
        ASSERT_EQ(d.mode(), howl_guard_mode::ducked);
        // a second trip half a second later starts the hold again
        d.run1(374, sig::quiet, true);
        d.tick1(sig::loud, true);
        EXPECT_EQ(d.mode(), howl_guard_mode::ducked);
        EXPECT_EQ(d.run1(k_release + 10, sig::quiet, true, howl_guard_mode::releasing), k_release - 1);
        EXPECT_EQ(d.reading().rearms, 0u);
        EXPECT_EQ(d.run1(k_ramp_up + 2, sig::quiet, true, howl_guard_mode::open), k_ramp_up - 1);
        EXPECT_EQ(d.gain_db(), sample(0));
        EXPECT_EQ(d.reading().ducks, 1u);
    }

    // Quiet binds when the hold is shorter: with a release hold of 0.5 s the walk's release waits
    // for the quiet time, 1 s, after the detector's last verdict.
    // @relation(CAT-HOWL-GUARD-004, scope=function)
    TYPED_TEST(howl_guard_formats, ReleaseWaitsForQuiet) {
        using sample = TypeParam;
        driver<sample> d(made<sample>(with<sample>(policy_of<sample>::defaults().with_release_hold(sample(0.5)))));
        ASSERT_EQ(d.run1(k_quiet, sig::quiet, true, howl_guard_mode::open), 374);
        d.run1(k_ramp_up + k_probate, sig::quiet, true);
        d.tick1(sig::loud, true);
        ASSERT_EQ(d.mode(), howl_guard_mode::ducked);
        EXPECT_EQ(d.run1(k_quiet + 5, sig::quiet, true, howl_guard_mode::releasing), k_quiet - 1);
    }

#if CATENAE_TEST_CANCELLER_LONG // a long check: the hosts and the M55

    // F to 2F: the verdict goes not ok and stays there. The lost verdict ducks once, the trip hold
    // after the ok's edge; the timer's re-arm releases rearm_timeout after the duck; then, the
    // verdict still not ok, nothing pumps for a minute. After the re-arm the lost verdict arms only
    // once the verdict has been ok for the release hold: ok a tick short of it, then lost, does not
    // duck; ok held, then lost, does.
    // @relation(CAT-HOWL-GUARD-004, CAT-HOWL-GUARD-005, scope=function)
    TYPED_TEST(howl_guard_formats, VerdictLostDucksOnceAndTheRearmDoesNotPump) {
        using sample = TypeParam;
        driver<sample> d(made<sample>());
        open_it(d, true);
        EXPECT_EQ(d.run1(k_trip + 5, sig::quiet, false, howl_guard_mode::ducked), k_trip - 1);
        EXPECT_EQ(d.reading().strikes, 0u);
        EXPECT_EQ(d.run1(k_rearm + 5, sig::quiet, false, howl_guard_mode::releasing), k_rearm - 1);
        EXPECT_EQ(d.reading().rearms, 1u);
        EXPECT_EQ(d.run1(k_ramp_up + 2, sig::quiet, false, howl_guard_mode::open), k_ramp_up - 1);
        EXPECT_EQ(d.run1(750 * 60, sig::quiet, false, howl_guard_mode::ducked), -1);
        EXPECT_EQ(d.reading().ducks, 1u);
        d.tick1(sig::quiet, true);
        EXPECT_EQ(d.run1(750 * 10, sig::quiet, false, howl_guard_mode::ducked), -1);
        d.run1(k_release - 1, sig::quiet, true);
        EXPECT_EQ(d.run1(750 * 10, sig::quiet, false, howl_guard_mode::ducked), -1);
        EXPECT_EQ(d.reading().ducks, 1u);
        d.run1(k_release, sig::quiet, true);
        EXPECT_EQ(d.run1(k_trip + 5, sig::quiet, false, howl_guard_mode::ducked), k_trip - 1);
        EXPECT_EQ(d.reading().ducks, 2u);
        // the walk's release (ok held while ducked) arms the lost verdict as before
        ASSERT_EQ(d.run1(k_release + 5, sig::quiet, true, howl_guard_mode::releasing), k_release - 1);
        EXPECT_EQ(d.run1(k_trip + 5, sig::quiet, false, howl_guard_mode::ducked), k_trip - 1);
        EXPECT_EQ(d.reading().ducks, 3u);
    }

#endif

    // ------------------------------------------------------------------- strikes and the latch

    // A trip in probation lowers the restore level by strike_db; the third (max_strikes) latches at
    // the level then (no cap: -9 dB) through ducked and releasing. The latch holds while the verdict
    // stays ok, and leaves on a fresh ok held for the release hold.
    // @relation(CAT-HOWL-GUARD-006, scope=function)
    TYPED_TEST(howl_guard_formats, StrikesBackOffAndTheThirdLatches) {
        using sample = TypeParam;
        driver<sample> d(made<sample>());
        open_it(d, false);
        for (std::uint32_t k = 1; k <= 3; ++k) {
            d.tick1(sig::loud, true);
            ASSERT_EQ(d.mode(), howl_guard_mode::ducked) << k;
            EXPECT_EQ(d.reading().strikes, k);
            EXPECT_EQ(d.reading().level_db, -sample(3) * static_cast<sample>(k));
            EXPECT_EQ(d.reading().latched, k == 3);
            d.run1(10, sig::quiet, true);
            EXPECT_EQ(d.gain_db(), -sample(3) * static_cast<sample>(k) - sample(20)) << k;
            ASSERT_GE(d.run1(k_release + 10, sig::quiet, true, howl_guard_mode::releasing), 0) << k;
            const howl_guard_mode arrive = k == 3 ? howl_guard_mode::latched : howl_guard_mode::open;
            ASSERT_GE(d.run1(k_ramp_up + 2, sig::quiet, true, arrive), 0) << k;
            EXPECT_EQ(d.gain_db(), -sample(3) * static_cast<sample>(k)) << k;
        }
        EXPECT_TRUE(d.reading().unprotected);
        // ok all along: no fresh edge, still latched
        EXPECT_EQ(d.run1(750 * 5, sig::quiet, true, howl_guard_mode::releasing), -1);
        d.tick1(sig::quiet, false);
        EXPECT_EQ(d.run1(k_release + 5, sig::quiet, true, howl_guard_mode::releasing), k_release - 1);
        EXPECT_FALSE(d.reading().latched);
        EXPECT_GE(d.run1(k_ramp_up + 2, sig::quiet, true, howl_guard_mode::open), 0);
        EXPECT_EQ(d.gain_db(), sample(-9));
        EXPECT_EQ(d.reading().strikes, 3u);
    }

    // The re-arm's time doubles a strike: one strike, the verdict not ok, releasing twice
    // rearm_timeout after the duck.
    // @relation(CAT-HOWL-GUARD-004, CAT-HOWL-GUARD-006, scope=function)
    TYPED_TEST(howl_guard_formats, RearmTimeoutDoublesPerStrike) {
        using sample = TypeParam;
        driver<sample> d(made<sample>());
        open_it(d, false);
        d.tick1(sig::loud, false);
        ASSERT_EQ(d.mode(), howl_guard_mode::ducked);
        ASSERT_EQ(d.reading().strikes, 1u);
        EXPECT_EQ(d.run1(2 * k_rearm + 5, sig::quiet, false, howl_guard_mode::releasing), 2 * k_rearm - 1);
    }

#if CATENAE_TEST_CANCELLER_LONG // a long check: the hosts and the M55

    // lost_in_probation_strikes, the default: a lost verdict while open in probation is a strike, as
    // a trip there is, so each walk's release that loses the verdict again backs the level off
    // strike_db, and the third latches (no cap: at -9 dB); a lost verdict after probation strikes
    // nothing. Off, the same losses strike nothing.
    // @relation(CAT-HOWL-GUARD-005, CAT-HOWL-GUARD-006, scope=function)
    TYPED_TEST(howl_guard_formats, LostInProbationIsAStrikeWhenEnabled) {
        using sample = TypeParam;
        EXPECT_TRUE(policy_of<sample>::defaults().lost_in_probation_strikes);
        {
            driver<sample> d(
                made<sample>(with<sample>(policy_of<sample>::defaults().with_lost_in_probation_strikes(false))));
            EXPECT_FALSE(d.configuration().numbers().lost_in_probation_strikes);
            open_it(d, false);
            for (int k = 1; k <= 3; ++k) {
                ASSERT_EQ(d.run1(k_trip + 5, sig::quiet, false, howl_guard_mode::ducked), k_trip - 1) << k;
                ASSERT_EQ(d.run1(k_release + 5, sig::quiet, true, howl_guard_mode::releasing), k_release - 1) << k;
                ASSERT_EQ(d.run1(k_ramp_up + 2, sig::quiet, true, howl_guard_mode::open), k_ramp_up - 1) << k;
            }
            EXPECT_EQ(d.reading().strikes, 0u);
            EXPECT_EQ(d.gain_db(), sample(0));
        }
        {
            driver<sample> d(made<sample>());
            EXPECT_TRUE(d.configuration().numbers().lost_in_probation_strikes);
            open_it(d, false);
            for (std::uint32_t k = 1; k <= 3; ++k) {
                ASSERT_EQ(d.run1(k_trip + 5, sig::quiet, false, howl_guard_mode::ducked), k_trip - 1) << k;
                EXPECT_FALSE(d.reading().tripped);
                EXPECT_EQ(d.reading().strikes, k);
                EXPECT_EQ(d.reading().level_db, -sample(3) * static_cast<sample>(k));
                EXPECT_EQ(d.reading().latched, k == 3);
                ASSERT_EQ(d.run1(k_release + 5, sig::quiet, true, howl_guard_mode::releasing), k_release - 1) << k;
                const howl_guard_mode arrive = k == 3 ? howl_guard_mode::latched : howl_guard_mode::open;
                ASSERT_EQ(d.run1(k_ramp_up + 2, sig::quiet, true, arrive), k_ramp_up - 1) << k;
                EXPECT_EQ(d.gain_db(), -sample(3) * static_cast<sample>(k)) << k;
            }
            EXPECT_TRUE(d.reading().unprotected);
        }
        {
            driver<sample> d(made<sample>());
            open_it(d, true);
            ASSERT_EQ(d.run1(k_trip + 5, sig::quiet, false, howl_guard_mode::ducked), k_trip - 1);
            EXPECT_EQ(d.reading().strikes, 0u);
        }
    }

#endif

    // The event clear releases a latch and the back-off: the gain ramps up to 0 dB, and it opens.
    // @relation(CAT-HOWL-GUARD-006, scope=function)
    TYPED_TEST(howl_guard_formats, ClearReleasesTheLatch) {
        using sample = TypeParam;
        driver<sample> d(made<sample>());
        open_it(d, false);
        for (int k = 1; k <= 3; ++k) {
            d.tick1(sig::loud, true);
            d.run1(k_release + 10, sig::quiet, true, howl_guard_mode::releasing);
            d.run1(k_ramp_up + 2, sig::quiet, true, k == 3 ? howl_guard_mode::latched : howl_guard_mode::open);
        }
        ASSERT_EQ(d.mode(), howl_guard_mode::latched);
        d.configuration().clear(d.current());
        EXPECT_EQ(d.mode(), howl_guard_mode::releasing);
        EXPECT_EQ(d.reading().strikes, 0u);
        EXPECT_GE(d.run1(k_ramp_up + 2, sig::quiet, true, howl_guard_mode::open), 0);
        EXPECT_EQ(d.gain_db(), sample(0));
        EXPECT_FALSE(d.reading().unprotected);
    }

    // -------------------------------------------------------------------- arming and the cap

#if CATENAE_TEST_CANCELLER_LONG // a long check: the hosts and the M55

    // Arming's liveness: without a cap a run that never declares stays arming at the arming gain and
    // is unprotected from arming_timeout; with the host's cap it ramps to the cap (open under it),
    // and a late declaration from there ramps to 0 dB and opens. A cap below the arming duck limits
    // arming's gain.
    // @relation(CAT-HOWL-GUARD-007, scope=function)
    TYPED_TEST(howl_guard_formats, ArmingTimesOutUnprotectedOrToTheCap) {
        using sample = TypeParam;
        {
            driver<sample> d(made<sample>());
            d.run1(k_timeout - 1, sig::quiet, false);
            EXPECT_FALSE(d.reading().unprotected);
            d.tick1(sig::quiet, false);
            EXPECT_TRUE(d.reading().unprotected);
            EXPECT_EQ(d.mode(), howl_guard_mode::arming);
            EXPECT_EQ(d.gain_db(), sample(-30));
        }
        {
            driver<sample> d(made<sample>(capped<sample>(-12.0)));
            EXPECT_EQ(d.gain_db(), sample(-30));
            EXPECT_EQ(d.run1(k_timeout + 5, sig::quiet, false, howl_guard_mode::open_capped), k_timeout - 1);
            EXPECT_TRUE(d.reading().unprotected);
            d.run1(k_ramp_up, sig::quiet, false);
            EXPECT_EQ(d.gain_db(), sample(-12));
            // the lost verdict is disarmed before a declaration
            EXPECT_EQ(d.run1(750 * 20, sig::quiet, false, howl_guard_mode::ducked), -1);
            EXPECT_EQ(d.run1(k_release + 5, sig::quiet, true, howl_guard_mode::releasing), k_release - 1);
            EXPECT_GE(d.run1(k_ramp_up + 2, sig::quiet, true, howl_guard_mode::open), 0);
            EXPECT_EQ(d.gain_db(), sample(0));
            EXPECT_FALSE(d.reading().unprotected);
        }
        {
            driver<sample> d(made<sample>(capped<sample>(-40.0)));
            EXPECT_EQ(d.gain_db(), sample(-40));
        }
    }

#endif

    // A trip while arming is a strike, starts the hold again, and neither latches nor leaves
    // arming; the declaration then waits for ok held and quiet.
    // @relation(CAT-HOWL-GUARD-002, CAT-HOWL-GUARD-006, scope=function)
    TYPED_TEST(howl_guard_formats, ArmingTripIsAStrikeAndRestartsTheHold) {
        using sample = TypeParam;
        driver<sample> d(made<sample>());
        d.run1(500, sig::quiet, true);
        d.tick1(sig::loud, true);
        EXPECT_EQ(d.mode(), howl_guard_mode::arming);
        EXPECT_EQ(d.reading().strikes, 1u);
        EXPECT_FALSE(d.reading().latched);
        EXPECT_EQ(d.run1(k_release + 5, sig::quiet, true, howl_guard_mode::open), k_release - 1);
        d.run1(k_ramp_up + 1, sig::quiet, true);
        EXPECT_EQ(d.gain_db(), sample(-3));
    }

#if CATENAE_TEST_CANCELLER_LONG // a long check: the hosts and the M55

    // The growth path ducks only while the verdict is not ok: a growing tone (the level catch off,
    // so that only growth can fire) open with the verdict ok is a hint; open under the cap (no
    // declaration) it is a trip.
    // @relation(CAT-HOWL-GUARD-003, scope=function)
    TYPED_TEST(howl_guard_formats, GrowthDucksOnlyWhileTheVerdictIsNotOk) {
        using sample = TypeParam;
        for (const bool ok : {true, false}) {
            auto spec                 = capped<sample>(-12.0);
            spec.detector.level_catch = false;
            driver<sample> d(made<sample>(spec));
            if (ok) {
                open_it(d, true);
            }
            else {
                d.run1(k_timeout + k_ramp_up + 10, sig::quiet, false);
                ASSERT_EQ(d.mode(), howl_guard_mode::open_capped);
            }
            // a tone growing 600 dB a second from -60 dB re 1
            bool fired = false;
            int  k     = 0;
            for (; k < 300 && !fired; ++k) {
                d.tone_amp = std::pow(10.0, (-60.0 + 600.0 * static_cast<double>(k) / 750.0) / 20.0);
                d.tick1(sig::tone, ok);
                fired = d.configuration().detector().trigger(d.current().detectors[0]) == catenae::howl_trigger::growth;
            }
            ASSERT_TRUE(fired) << ok;
            std::printf("[ howl guard ] the growth fired %d ticks into the tone, the verdict %s\n", k,
                        ok ? "ok" : "not ok");
            if (ok) {
                EXPECT_EQ(d.mode(), howl_guard_mode::open);
                EXPECT_EQ(d.reading().hints, 1u);
                EXPECT_EQ(d.reading().ducks, 0u);
            }
            else {
                EXPECT_EQ(d.mode(), howl_guard_mode::ducked);
                EXPECT_EQ(d.reading().hints, 0u);
            }
        }
    }

#endif

    // ---------------------------------------------------------------- a restart, the watchdog

    // The canceller restarting (A' back to 0 dB) sends an open microphone to arming: the gain ramps
    // down over the attack, and the declaration is forgotten.
    // @relation(CAT-HOWL-GUARD-008, scope=function)
    TYPED_TEST(howl_guard_formats, RestartSendsAnOpenMicToArming) {
        using sample = TypeParam;
        driver<sample> d(made<sample>());
        open_it(d, true);
        d.tick({sig::quiet}, {false}, 1.0);
        EXPECT_EQ(d.mode(), howl_guard_mode::arming);
        EXPECT_FALSE(d.reading().declared);
        d.run1(4, sig::quiet, false);
        EXPECT_EQ(d.gain_db(), sample(-30));
    }

    // MuTap's watchdog: a residual or a statistic that is not finite sends the microphone to arming
    // as a restart does, its detector reset and its verdict a finite not ok, and is counted; its
    // gains stay finite, and the guard declares again from the next finite hop.
    // @relation(CAT-HOWL-GUARD-008, scope=function)
    TYPED_TEST(howl_guard_formats, WatchdogArmsOnANonFiniteBlock) {
        using sample                  = TypeParam;
        constexpr sample          nan = std::numeric_limits<sample>::quiet_NaN();
        constexpr sample          inf = std::numeric_limits<sample>::infinity();
        driver<sample>            d(made<sample>());
        std::array<sample, k_hop> quiet{};
        lcg_noise                 noise(11);
        for (sample& x : quiet) {
            x = static_cast<sample>(1e-3 * noise.next());
        }
        open_it(d, false);
        d.tick1(sig::loud, true); // a strike, which the watchdog keeps
        ASSERT_EQ(d.reading().strikes, 1u);
        d.run1(k_release + 10, sig::quiet, true, howl_guard_mode::releasing);
        d.run1(k_ramp_up + 2, sig::quiet, true, howl_guard_mode::open);
        ASSERT_EQ(d.mode(), howl_guard_mode::open);
        std::array<sample, k_hop> broken = quiet;
        broken[10]                       = nan;
        const std::array<std::pair<const std::array<sample, k_hop>*, std::array<sample, 2>>, 4> hops{{
            {&broken, {sample(1e-3), sample(0.5)}}, // a residual not a number
            {&quiet, {nan, sample(0.5)}},           // A' not a number
            {&quiet, {sample(1e-3), inf}},          // D infinite
            {&quiet, {-inf, sample(0.5)}},          // A' minus infinity
        }};
        std::uint32_t                                                                           count = 0;
        for (const auto& [residual, ad] : hops) {
            d.tick_with(*residual, ad[0], ad[1]);
            ++count;
            const auto r = d.reading();
            EXPECT_EQ(r.watchdog, count);
            EXPECT_EQ(r.mode, howl_guard_mode::arming);
            EXPECT_FALSE(r.declared);
            EXPECT_FALSE(r.ok);
            EXPECT_EQ(r.uncertainty, sample(1));
            EXPECT_EQ(r.shadow, sample(1));
            EXPECT_EQ(r.strikes, 1u);
            for (std::size_t i = 0; i < k_hop; ++i) {
                ASSERT_TRUE(std::isfinite(d.gains()[i])) << count << " " << i;
            }
            EXPECT_TRUE(std::isfinite(d.configuration().detector().power(d.current().detectors[0])));
        }
        d.run1(4, sig::quiet, true);
        EXPECT_EQ(d.gain_db(), sample(-30));
        // finite again: ok held and quiet declares, to the level its strike left
        EXPECT_EQ(d.run1(k_release + 5, sig::quiet, true, howl_guard_mode::open), k_release - 5);
        d.run1(k_ramp_up + 1, sig::quiet, true);
        EXPECT_EQ(d.gain_db(), sample(-3));
        EXPECT_EQ(d.reading().watchdog, 4u);
    }

    // ----------------------------------------------------------------- several microphones

#if CATENAE_TEST_CANCELLER_LONG // a long check: the hosts and the M55

    // Attribution: a howl tripping microphone 1 with microphone 0 carrying the line 10.5 dB lower
    // ducks microphone 1 alone; trips continuing the attack and 50 ms later duck every microphone
    // (the fallback). Equal lines duck both at once. The bus gain carries the deepest duck, relative
    // to its restore level.
    // @relation(CAT-HOWL-GUARD-009, scope=function)
    TYPED_TEST(howl_guard_formats, AttributionDucksTheLoudestThenFallsBack) {
        using sample     = TypeParam;
        const auto open2 = [](driver<sample, 2>& d) {
            for (long i = 0; i < k_release + k_ramp_up + k_probate; ++i) {
                d.tick({sig::quiet, sig::quiet}, {true, true});
            }
            ASSERT_EQ(d.mode(0), howl_guard_mode::open);
            ASSERT_EQ(d.mode(1), howl_guard_mode::open);
        };
        using two = driver<sample, 2>;
        using g2  = guard_of<sample, 2>;
        {
            two d(made<sample, 2>());
            open2(d);
            d.tone_amp = 0.6;
            d.tick({sig::tone, sig::loud}, {true, true});
            EXPECT_EQ(d.mode(0), howl_guard_mode::open);
            EXPECT_EQ(d.mode(1), howl_guard_mode::ducked);
            EXPECT_EQ(g2::fallbacks(d.current()), 0u);
            for (int k = 0; k < 4; ++k) {
                d.tick({sig::quiet, sig::quiet}, {true, true});
            }
            // the bus gain: microphone 1's duck, landed; microphone 0 gives nothing
            const sample* bus = g2::bus(d.current());
            EXPECT_NEAR(static_cast<double>(bus[k_hop - 1]), 0.1, 1e-5);
            // the howl goes on at microphone 1
            long fell = -1;
            for (long k = 0; k < 2 * k_window && fell < 0; ++k) {
                d.tick({sig::tone, sig::loud}, {true, true});
                if (d.mode(0) == howl_guard_mode::ducked) {
                    fell = k;
                }
            }
            EXPECT_GE(fell, 0);
            EXPECT_EQ(g2::fallbacks(d.current()), 1u);
            std::printf("[ howl guard ] the fallback ducked microphone 0 %ld ticks into the howl's return\n", fell);
        }
        {
            two d(made<sample, 2>());
            open2(d);
            d.tick({sig::loud, sig::loud}, {true, true});
            EXPECT_EQ(d.mode(0), howl_guard_mode::ducked);
            EXPECT_EQ(d.mode(1), howl_guard_mode::ducked);
        }
        {
            two d(made<sample, 2>());
            open2(d);
            for (std::size_t i = 0; i < k_hop; ++i) {
                EXPECT_EQ(g2::bus(d.current())[i], sample(1));
            }
        }
    }

#endif

    // reset() returns every microphone to the state reset makes: arming.
    // @relation(CAT-HOWL-GUARD-002, scope=function)
    TYPED_TEST(howl_guard_formats, ResetRestoresTheConstructedState) {
        using sample = TypeParam;
        driver<sample> d(made<sample>());
        open_it(d, false);
        d.tick1(sig::loud, true);
        ASSERT_EQ(d.reading().strikes, 1u);
        d.reset();
        EXPECT_EQ(d.mode(), howl_guard_mode::arming);
        EXPECT_EQ(d.gain_db(), sample(-30));
        EXPECT_EQ(d.reading().strikes, 0u);
        EXPECT_EQ(d.reading().ducks, 0u);
        EXPECT_FALSE(d.reading().declared);
        EXPECT_EQ(d.run1(k_release + 5, sig::quiet, true, howl_guard_mode::open), k_release - 1);
    }

    // MuTap's set_policy() clamped a policy out of range; catenae's from_spec() refuses one, so a policy
    // is a guard made again, set over the same state. The cap moves arming's gain, and removed it
    // sends a microphone open under it back to arming from the next hop.
    // @relation(CAT-HOWL-GUARD-001, CAT-HOWL-GUARD-007, scope=function)
    TYPED_TEST(howl_guard_formats, PolicyIsRefusedOutOfRangeAndTheCapMoves) {
        using sample     = TypeParam;
        const auto p     = policy_of<sample>::defaults();
        const auto made1 = [](const policy_of<sample>& policy) {
            return guard_of<sample>::from_spec(with<sample>(policy), static_cast<sample>(k_fs), k_hop);
        };
        EXPECT_EQ(made1(p.with_duck_db(std::numeric_limits<sample>::quiet_NaN())).error(), status::invalid_argument);
        EXPECT_EQ(made1(p.with_attack(sample(-0.005))).error(), status::out_of_range);
        EXPECT_EQ(made1(p.with_max_strikes(0u)).error(), status::out_of_range);
        EXPECT_EQ(made1(p.with_max_strikes(17u)).error(), status::out_of_range);
        EXPECT_EQ(made1(p.with_strike_db(sample(1e9))).error(), status::out_of_range);
        EXPECT_EQ(made1(p.with_capped(true).with_cap_db(sample(5))).error(), status::out_of_range);
        EXPECT_TRUE(made1(p.with_capped(true).with_cap_db(sample(0))).has_value());
        driver<sample> d(made<sample>());
        EXPECT_EQ(guard_of<sample>::microphones, 1u);
        EXPECT_EQ(d.configuration().detector().design().numbers().hop, k_hop);
        d.set(made<sample>(capped<sample>(-45.0)));
        d.tick1(sig::quiet, false);
        d.run1(4, sig::quiet, false);
        EXPECT_EQ(d.gain_db(), sample(-45));
        d.set(made<sample>(capped<sample>(-12.0)));
        d.run1(k_timeout + 10, sig::quiet, false);
        ASSERT_EQ(d.mode(), howl_guard_mode::open_capped);
        d.set(made<sample>());
        EXPECT_TRUE(d.current().capped) << "a design is set between calls and acts from the next hop";
        EXPECT_EQ(d.mode(), howl_guard_mode::open_capped);
        d.tick1(sig::quiet, false);
        EXPECT_FALSE(d.current().capped);
        EXPECT_EQ(d.mode(), howl_guard_mode::arming);
    }

#if CATENAE_TEST_CANCELLER_LONG // a long check: the hosts and the M55

    // The cap is what opens without a declaration: without one, arming's timeout makes the
    // microphone unprotected and it stays arming at the arming gain for good (a minute here); one
    // latched before any declaration (its floor the cap) arms again when the cap is removed.
    // @relation(CAT-HOWL-GUARD-006, CAT-HOWL-GUARD-007, scope=function)
    TYPED_TEST(howl_guard_formats, WithoutACapNothingOpensWithoutADeclaration) {
        using sample = TypeParam;
        {
            driver<sample> d(made<sample>());
            EXPECT_EQ(d.run1(750 * 60, sig::quiet, false, howl_guard_mode::open_capped), -1);
            EXPECT_EQ(d.mode(), howl_guard_mode::arming);
            EXPECT_TRUE(d.reading().unprotected);
            EXPECT_EQ(d.gain_db(), sample(-30));
            EXPECT_EQ(d.reading().in_mode, 750u * 60u); // MuTap's time in its state, 60 s
        }
        driver<sample> d(made<sample>(capped<sample>(-12.0)));
        ASSERT_EQ(d.run1(k_timeout + 5, sig::quiet, false, howl_guard_mode::open_capped), k_timeout - 1);
        // three trips, each in probation of (re-)entering open under the cap, released by the timer
        // (the verdict never ok): the third latches
        for (std::uint32_t k = 1; k <= 3; ++k) {
            d.run1(k_ramp_up + 2, sig::quiet, false);
            d.tick1(sig::loud, false);
            ASSERT_EQ(d.mode(), howl_guard_mode::ducked) << k;
            ASSERT_EQ(d.reading().strikes, k);
            const howl_guard_mode arrive = k == 3 ? howl_guard_mode::latched : howl_guard_mode::open_capped;
            ASSERT_GE(d.run1((k_rearm << k) + k_ramp_up + 10, sig::quiet, false, arrive), 0) << k;
        }
        EXPECT_TRUE(d.reading().latched);
        EXPECT_FALSE(d.reading().declared);
        d.run1(k_ramp_up + 2, sig::quiet, false);
        EXPECT_EQ(d.gain_db(), sample(-12));
        d.set(made<sample>());
        d.tick1(sig::quiet, false);
        EXPECT_EQ(d.mode(), howl_guard_mode::arming);
        EXPECT_FALSE(d.reading().latched);
        d.run1(10, sig::quiet, false);
        EXPECT_EQ(d.gain_db(), sample(-30));
    }

#endif

    // ------------------------------------------------------------------------- the soundcheck

    // The soundcheck: its window of hops into histograms of 0.1 dB bins (later hops are not
    // sampled), the median, the 95th percentile and the maximum as bins' centres, and the suggested
    // thresholds each median and the policy's margin. Written back by with_thresholds(), the
    // microphone runs on them (reset keeps them; a guard made again has the policy's), and the lost
    // verdict needs an ok under them first.
    // @relation(CAT-HOWL-GUARD-010, CAT-HOWL-GUARD-001, scope=function)
    TYPED_TEST(howl_guard_formats, SoundcheckSamplesSuggestsAndApplies) {
        using sample        = TypeParam;
        using guard         = guard_of<sample>;
        const auto     spec = with<sample>(policy_of<sample>::defaults()
                                               .with_soundcheck(sample(1)) // 750 ticks
                                               .with_soundcheck_d_margin_db(sample(2))
                                               .with_soundcheck_a_margin_db(sample(3)));
        driver<sample> d(made<sample>(spec));
        open_it(d, true);
        d.configuration().begin_soundcheck(d.current());
        EXPECT_TRUE(guard::soundchecking(d.current()));
        // 600 ticks at D -8.04 and A' -30.04 dB, 150 at -2.04 and -20.04 (bins' centres -8.05 and
        // -2.05, -30.05 and -20.05), then 150 more the window no longer takes
        for (int k = 0; k < 600; ++k) {
            d.tick_db(-8.04, -30.04);
        }
        EXPECT_TRUE(guard::soundchecking(d.current()));
        for (int k = 0; k < 150; ++k) {
            d.tick_db(-2.04, -20.04);
        }
        EXPECT_FALSE(guard::soundchecking(d.current()));
        for (int k = 0; k < 150; ++k) {
            d.tick_db(-50.0, -90.0);
        }
        EXPECT_EQ(d.mode(), howl_guard_mode::open);
        d.configuration().end_soundcheck(d.current());
        const catenae::howl_guard_soundcheck<sample> sc = d.reading().soundcheck;
        EXPECT_EQ(sc.hops, 750u);
        EXPECT_NEAR(static_cast<double>(sc.d_median_db), -8.05, 1e-5);
        EXPECT_NEAR(static_cast<double>(sc.d_p95_db), -2.05, 1e-5);
        EXPECT_NEAR(static_cast<double>(sc.d_max_db), -2.05, 1e-5);
        EXPECT_NEAR(static_cast<double>(sc.a_median_db), -30.05, 1e-5);
        EXPECT_NEAR(static_cast<double>(sc.a_p95_db), -20.05, 1e-5);
        EXPECT_NEAR(static_cast<double>(sc.a_max_db), -20.05, 1e-5);
        EXPECT_NEAR(static_cast<double>(sc.d_db), -6.05, 1e-5);
        EXPECT_NEAR(static_cast<double>(sc.a_db), -27.05, 1e-5);
        EXPECT_EQ(d.configuration().d_threshold(0), catenae::detail::guard_power(sample(-1.235)));
        // written back: D -5 dB is now not ok, but the lost verdict needs an ok first
        d.set(d.configuration().with_thresholds(0, sc.d_db, sc.a_db));
        EXPECT_EQ(d.configuration().d_threshold(0), catenae::detail::guard_power(sc.d_db));
        EXPECT_NEAR(static_cast<double>(d.configuration().d_threshold(0)), std::pow(10.0, -0.605), 1e-5);
        EXPECT_NEAR(static_cast<double>(d.configuration().a_threshold(0)), std::pow(10.0, -2.705), 1e-7);
        for (long k = 0; k < 2 * k_trip; ++k) {
            d.tick_db(-5.0, -30.0);
        }
        EXPECT_FALSE(d.reading().ok);
        EXPECT_EQ(d.mode(), howl_guard_mode::open);
        d.tick_db(-7.0, -30.0);
        EXPECT_TRUE(d.reading().ok);
        for (long k = 0; k < k_trip; ++k) {
            d.tick_db(-5.0, -30.0);
        }
        EXPECT_EQ(d.mode(), howl_guard_mode::ducked);
        // reset keeps them; the guard made again from a policy has the policy's
        const sample written = d.configuration().d_threshold(0);
        d.reset();
        EXPECT_EQ(d.configuration().d_threshold(0), written);
        const guard again = made<sample>(with<sample>(policy_of<sample>::defaults().with_d_db(sample(-3))));
        EXPECT_EQ(again.d_threshold(0), catenae::detail::guard_power(sample(-3)));
        EXPECT_EQ(again.a_threshold(0), catenae::detail::guard_power(sample(-23.842)));
        d.set(again);
        // nothing sampled: nothing suggested, the thresholds written back unmoved
        d.configuration().begin_soundcheck(d.current());
        d.configuration().end_soundcheck(d.current());
        const catenae::howl_guard_soundcheck<sample> none = d.reading().soundcheck;
        EXPECT_EQ(none.hops, 0u);
        const guard unmoved = d.configuration().with_thresholds(0, none.d_db, none.a_db);
        std::printf("[ howl guard ] nothing sampled suggests D %g and A' %g dB\n", static_cast<double>(none.d_db),
                    static_cast<double>(none.a_db));
        EXPECT_EQ(unmoved.d_threshold(0), again.d_threshold(0));
        EXPECT_EQ(unmoved.a_threshold(0), again.a_threshold(0));
        // values out of range land in the end bins
        d.configuration().begin_soundcheck(d.current());
        d.tick_db(-200.0, 50.0);
        d.configuration().end_soundcheck(d.current());
        const catenae::howl_guard_soundcheck<sample> ends = d.reading().soundcheck;
        EXPECT_NEAR(static_cast<double>(ends.d_median_db), -59.95, 1e-5);
        EXPECT_NEAR(static_cast<double>(ends.a_median_db), 19.95, 1e-5);
    }

    // ------------------------------------------------------------- the guard in a canceller

    namespace cn = catenae_test::cancellers;

    /// MuTap's chain's canceller: the Kalman core behind the speech prewhitening at hop 64 over 4
    /// partitions, its shadow 2, and its guard.
    template <typename S, std::size_t Mics = 1>
    using guarded_canceller =
        catenae::canceller<S, 1, Mics, k_hop, 4, catenae::kalman, cn::speech_whitening<S>, guard_of<S, Mics>>;

    template <typename S, std::size_t Mics = 1>
    using unguarded_canceller = catenae::canceller<S, 1, Mics, k_hop, 4, catenae::kalman, cn::speech_whitening<S>>;

    // MuTap's chain hook, a guarded canceller: the guard runs on every hop, the references and
    // estimates are the unguarded canceller's bit for bit and each residual is exactly the guard's
    // gain times the unguarded one (arming's -30 dB here); a permissive policy, set as a design
    // between calls, declares at once, and the canceller's reset arms the guard again.
    // @relation(CAT-CANCELLER-046, CAT-CANCELLER-048, CAT-HOWL-GUARD-002, scope=function)
    TYPED_TEST(howl_guard_formats, GuardedCancellerRunsTheGuardAndResets) {
        using sample    = TypeParam;
        using guarded   = guarded_canceller<sample>;
        using unguarded = unguarded_canceller<sample>;
        guarded         c{guarded::design_type::from_table(cn::kalman_defaults<sample>(), cn::speech_numbers<sample>(),
                                                           made<sample>())};
        const unguarded u{
            unguarded::design_type::from_table(cn::kalman_defaults<sample>(), cn::speech_numbers<sample>())};
        cn::memory<guarded>   mc(c);
        cn::memory<unguarded> mu(u);
        lcg_noise             noise(3);
        std::vector<sample>   in(2 * k_hop);
        std::vector<sample>   out_c(3 * k_hop);
        std::vector<sample>   out_u(3 * k_hop);
        const auto            hop = [&]() {
            for (std::size_t i = 0; i < k_hop; ++i) {
                in[2 * i]     = static_cast<sample>(0.5 * noise.next());
                in[2 * i + 1] = static_cast<sample>(0.1 * noise.next()); // -25 dB re 1: under the ceiling
            }
            EXPECT_EQ(c.run(*mc.state, *mc.workspace, in, out_c), k_hop);
            EXPECT_EQ(u.run(*mu.state, *mu.workspace, in, out_u), k_hop);
        };
        for (int blk = 0; blk < 50; ++blk) {
            hop();
            const sample* g = guarded::guard_type::gains(mc.state->guard, 0);
            for (std::size_t i = 0; i < k_hop; ++i) {
                ASSERT_TRUE(cn::same_bits(out_c[3 * i], out_u[3 * i])) << blk << " " << i;
                ASSERT_TRUE(cn::same_bits(out_c[3 * i + 2], out_u[3 * i + 2])) << blk << " " << i;
                ASSERT_TRUE(cn::same_bits(out_c[3 * i + 1], g[i] * out_u[3 * i + 1])) << blk << " " << i;
            }
        }
        EXPECT_EQ(guarded::reading(*mc.state).microphones[0].guard.mode, howl_guard_mode::arming);
        const auto permissive = made<sample>(with<sample>(policy_of<sample>::defaults()
                                                              .with_d_db(sample(100))
                                                              .with_a_db(sample(100))
                                                              .with_release_hold(sample(0))
                                                              .with_quiet(sample(0))
                                                              .with_restart_a_db(sample(120))));
        c.set_design(c.design().with_guard(permissive));
        for (int blk = 0; blk < 3; ++blk) {
            hop();
        }
        EXPECT_EQ(guarded::reading(*mc.state).microphones[0].guard.mode, howl_guard_mode::open);
        c.reset(*mc.state);
        const auto r = guarded::reading(*mc.state).microphones[0].guard;
        EXPECT_EQ(r.mode, howl_guard_mode::arming);
        EXPECT_EQ(r.gain_db, sample(-30));
    }

    // Without a guard the canceller is the canceller it was: no_guard written is the type without
    // it, its design's loop period changes nothing, its outputs at two microphones are those of a
    // design given a loop period, bit for bit, and it has no bus gain, no fallback and no
    // soundcheck.
    // @relation(CAT-CANCELLER-046, CAT-CANCELLER-048, CAT-CANCELLER-DESIGN-016, scope=function)
    TYPED_TEST(howl_guard_formats, CancellerWithoutAGuardIsUnchanged) {
        using sample = TypeParam;
        using two    = unguarded_canceller<sample, 2>;
        using same   = catenae::canceller<sample, 1, 2, k_hop, 4, catenae::kalman, cn::speech_whitening<sample>,
                                          catenae::no_guard>;
        static_assert(std::is_same<two, same>::value, "no guard is the default");
        static_assert(!catenae::is_chain<two>::value, "without a guard a canceller is held to the size of a stage");
        const two       a{two::design_type::from_table(cn::kalman_defaults<sample>(), cn::speech_numbers<sample>())};
        const two       b{a.design().with_loop_period(480)};
        cn::memory<two> ma(a);
        cn::memory<two> mb(b);
        lcg_noise       noise(5);
        std::vector<sample> in(3 * k_hop);
        std::vector<sample> oa(5 * k_hop);
        std::vector<sample> ob(5 * k_hop);
        for (int blk = 0; blk < 40; ++blk) {
            for (std::size_t i = 0; i < k_hop; ++i) {
                in[3 * i + 1] = static_cast<sample>(noise.next());
                in[3 * i + 2] = static_cast<sample>(noise.next());
                in[3 * i]     = static_cast<sample>(0.25 * noise.next());
            }
            ASSERT_EQ(a.run(*ma.state, *ma.workspace, in, oa), k_hop);
            ASSERT_EQ(b.run(*mb.state, *mb.workspace, in, ob), k_hop);
            for (std::size_t i = 0; i < oa.size(); ++i) {
                ASSERT_TRUE(cn::same_bits(oa[i], ob[i])) << blk << " " << i;
            }
        }
        EXPECT_EQ(two::bus_gain(*ma.state), nullptr);
        const auto r = two::reading(*ma.state);
        EXPECT_EQ(r.fallbacks, 0u);
        EXPECT_FALSE(r.soundchecking);
        EXPECT_EQ(r.hops, 40u);
    }

    // --------------------------------------------------------------------------- the design

    // from_spec() refuses what MuTap's constructor threw on, by its status; the detector is made at the
    // guard's rate and hop; from_table() makes a constant of a table from_spec() would make, and a
    // table that fails reaches the handler; with_thresholds() clamps as MuTap's set_thresholds()
    // does, keeping a value that is not finite.
    // @relation(CAT-HOWL-GUARD-001, scope=function)
    TYPED_TEST(howl_guard_formats, RejectsBadConfigs) {
        using sample          = TypeParam;
        using guard           = guard_of<sample>;
        const auto       spec = spec_of<sample>::defaults();
        constexpr sample nan  = std::numeric_limits<sample>::quiet_NaN();
        EXPECT_TRUE(guard::from_spec(spec, sample(48000), k_hop).has_value());
        EXPECT_EQ(guard::from_spec(spec, sample(0), k_hop).error(), status::invalid_argument);
        EXPECT_EQ(guard::from_spec(spec, nan, k_hop).error(), status::invalid_argument);
        EXPECT_EQ(guard::from_spec(spec, sample(48000), 0).error(), status::invalid_argument);
        EXPECT_EQ(guard::from_spec(spec.with_shadow_time(sample(0)), sample(48000), k_hop).error(),
                  status::invalid_argument);
        EXPECT_EQ(guard::from_spec(spec.with_shadow_time(sample(-0.1)), sample(48000), k_hop).error(),
                  status::invalid_argument);
        EXPECT_EQ(guard::from_spec(spec.with_policy(spec.policy.with_trip_hold(nan)), sample(48000), k_hop).error(),
                  status::invalid_argument);
        auto high             = spec;
        high.detector.f_hi_hz = sample(30000); // past the rate's half: the detector's refusal
        EXPECT_EQ(guard::from_spec(high, sample(48000), k_hop).error(), status::out_of_range);
        // the detector's rate is the guard's, and its hop: a detector whose type holds another refuses
        EXPECT_EQ(guard::from_spec(spec, sample(48000), 64).value().detector().design().numbers().hop, 64u);
        EXPECT_EQ(guard::from_spec(spec, sample(48000), 64).value().detector().design().numbers().rate, sample(48000));
        EXPECT_EQ(guard::from_spec(spec, sample(48000), 32).error(), status::out_of_range);
        using guard_32   = catenae::howl_guard<sample, 1, catenae::howl_detector<sample, 1, 32, 32>>;
        const auto at_32 = guard_32::from_spec(guard_32::spec_type::defaults(), sample(48000), 32);
        ASSERT_TRUE(at_32.has_value());
        EXPECT_EQ(at_32->detector().design().numbers().hop, 32u);
        EXPECT_EQ(guard::from_spec(spec, sample(48000), 64).value().numbers().release_ticks, 1125u);
        EXPECT_EQ(at_32->numbers().release_ticks, 2250u);
        // the table
        const guard                               g = made<sample>();
        const catenae::howl_guard_numbers<sample> n = g.numbers();
        EXPECT_EQ(n.trip_ticks, static_cast<std::uint32_t>(k_trip));
        EXPECT_EQ(n.release_ticks, static_cast<std::uint32_t>(k_release));
        EXPECT_EQ(n.quiet_ticks, static_cast<std::uint32_t>(k_quiet));
        EXPECT_EQ(n.timeout_ticks, static_cast<std::uint32_t>(k_timeout));
        EXPECT_EQ(n.rearm_ticks, static_cast<std::uint32_t>(k_rearm));
        EXPECT_EQ(n.probation_ticks, static_cast<std::uint32_t>(k_probate));
        EXPECT_EQ(n.window_ticks, static_cast<std::uint32_t>(k_window));
        EXPECT_EQ(n.attack_frames, 240u);
        EXPECT_EQ(n.release_frames, 9600u);
        constexpr catenae::howl_guard_numbers<sample> table{
            sample(0.75), sample(0.004), sample(0.79), sample(-30), sample(20), sample(3), sample(0), sample(0.5),
            sample(0.97), sample(4),     sample(3),    225u,        1125u,      750u,      7500u,     3750u,
            7500u,        45000u,        42u,          22500u,      240u,       9600u,     3u,        false,
            true};
        constexpr catenae::howl_detector_numbers<sample> detector_table{sample(48000),
                                                                        64u,
                                                                        sample(-7.3219),
                                                                        sample(-0.585),
                                                                        sample(14),
                                                                        sample(0.99584),
                                                                        sample(0.99958),
                                                                        16u,
                                                                        sample(480),
                                                                        sample(0.3),
                                                                        sample(0.04),
                                                                        sample(7.9433),
                                                                        sample(144),
                                                                        sample(20),
                                                                        true,
                                                                        sample(0.2512),
                                                                        sample(316.23),
                                                                        sample(7.9433),
                                                                        sample(3.3e-4),
                                                                        150u,
                                                                        sample(0.99335),
                                                                        sample(0.99834)};
        constexpr guard constant = guard::from_table(table, guard::detector_type::from_table(detector_table));
        static_assert(constant.numbers().release_ticks == 1125u, "a table from_spec() would make is a constant");
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(guard::from_table(n, g.detector())));
        const auto rejects = [&](const catenae::howl_guard_numbers<sample>& bad) {
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                                 static_cast<void>(guard::from_table(bad, g.detector())));
        };
        auto bad        = n;
        bad.d_threshold = nan;
        rejects(bad);
        bad             = n;
        bad.a_threshold = sample(0);
        rejects(bad);
        bad             = n;
        bad.attribution = sample(1.5);
        rejects(bad);
        bad                  = n;
        bad.shadow_smoothing = sample(1);
        rejects(bad);
        bad            = n;
        bad.trip_ticks = 0;
        rejects(bad);
        bad             = n;
        bad.max_strikes = 17;
        rejects(bad);
        bad        = n;
        bad.cap_db = sample(1);
        rejects(bad);
        // with_thresholds() clamps, and keeps a value that is not finite
        const guard clamped = g.with_thresholds(0, sample(500), nan);
        EXPECT_EQ(clamped.d_threshold(0), catenae::detail::guard_power(sample(120)));
        EXPECT_EQ(clamped.a_threshold(0), g.a_threshold(0));
        EXPECT_EQ(g.with_thresholds(0, sample(-500), sample(-500)).a_threshold(0),
                  catenae::detail::guard_power(sample(-300)));
    }

    // MuTap's real-time contract: every entry after the design is noexcept.
    // @relation(CAT-HOWL-GUARD-001, scope=function)
    TEST(howl_guard_design, EntryPointsAreNoexcept) {
        using gf = guard_of<float, 2>;
        using gd = guard_of<double>;
        using sf = gf::state<k_hop>;
        using sd = gd::state<k_hop>;
        static_assert(noexcept(gf::from_spec(gf::spec_type::defaults(), 48000.0f, k_hop)), "");
        static_assert(noexcept(std::declval<const gf&>().analyze(std::declval<sf&>(), 0, nullptr, 1, 1.0f, 1.0f)), "");
        static_assert(noexcept(std::declval<const gf&>().update(std::declval<sf&>())), "");
        static_assert(noexcept(gf::apply(std::declval<const sf&>(), 0, nullptr, nullptr, 1)), "");
        static_assert(noexcept(gf::gains(std::declval<const sf&>(), 0)), "");
        static_assert(noexcept(gf::bus(std::declval<const sf&>())), "");
        static_assert(noexcept(gf::reading(std::declval<const sf&>(), 0)), "");
        static_assert(noexcept(gf::fallbacks(std::declval<const sf&>())), "");
        static_assert(noexcept(gf::soundchecking(std::declval<const sf&>())), "");
        static_assert(noexcept(std::declval<const gf&>().reset(std::declval<sf&>())), "");
        static_assert(noexcept(std::declval<const gf&>().clear(std::declval<sf&>())), "");
        static_assert(noexcept(std::declval<const gf&>().begin_soundcheck(std::declval<sf&>())), "");
        static_assert(noexcept(std::declval<const gf&>().end_soundcheck(std::declval<sf&>())), "");
        static_assert(noexcept(std::declval<const gf&>().with_thresholds(0, 0.0f, 0.0f)), "");
        static_assert(noexcept(std::declval<const gf&>().with_loop_period(480u)), "");
        static_assert(noexcept(std::declval<const gd&>().update(std::declval<sd&>())), "");
        static_assert(noexcept(std::declval<const gd&>().analyze(std::declval<sd&>(), 0, nullptr, 1, 1.0, 1.0)), "");
        static_assert(std::is_trivially_copyable<gf>::value && std::is_trivially_copyable<gd>::value,
                      "a guard is a configuration");
        using cf = guarded_canceller<float>;
        static_assert(noexcept(cf::bus_gain(std::declval<const cf::state&>())), "");
        static_assert(noexcept(std::declval<const cf&>().clear(std::declval<cf::state&>())), "");
        static_assert(noexcept(std::declval<const cf&>().begin_soundcheck(std::declval<cf::state&>())), "");
        static_assert(noexcept(std::declval<const cf&>().end_soundcheck(std::declval<cf::state&>())), "");
        SUCCEED();
    }

} // namespace
