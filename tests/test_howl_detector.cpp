/// @file test_howl_detector.cpp
/// @brief `howl_detector` (include/catenae/howl_detector.h): the analyzer's contract under any split, its
/// channels, its resonators, its designer's refusals, its three paths beside MuTap's detector, the hold,
/// silence, reset, the loop period, and the two limits.
//
// Copyright 2026 Timothy Place
//
// MuTap's tests/test_howl_detector.cpp at c6ce7a7 (NOTICE.md), carried onto the analyzer. MuTap's detector,
// carried into the battery (cancellers/howl_detector.h), runs beside it on MuTap's own signals, so each
// verdict's hop is measured against the detector the stage was written from: the stage compares its
// thresholds as ratios and its levels by catenae's log2 where MuTap calls the maths library, and on
// these signals no decision moves. MuTap's harmonic readouts are not carried: they were readouts and
// gated nothing. The signals are made in double on every target, a tone by a rotation.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "analyzer_support.h"
#include "cancellers/closed_loop.h"
#include "cancellers/howl_detector.h"
#include "cancellers/rooms.h"
#include "catenae/howl_detector.h"
#include "catenae_test/check_trap.h"

namespace {

    using catenae::howl_detector;
    using catenae::howl_detector_spec;
    using catenae::howl_trigger;
    using catenae::status;
    namespace cn = catenae_test::cancellers;

    constexpr double      k_fs  = 48000.0;
    constexpr std::size_t k_hop = 64;
    constexpr double      k_pi  = 3.141592653589793238462643383279502884;

    /// Uniform noise in [-1, 1) from a 64-bit congruential generator, MuTap's: the same values on every
    /// target.
    class lcg_noise {
      public:
        explicit lcg_noise(std::uint64_t seed)
        : m_state(seed) {}

        double next() {
            m_state = m_state * 6364136223846793005ULL + 1442695040888963407ULL;
            return static_cast<double>(m_state >> 11u) * 0x1.0p-52 - 1.0;
        }

      private:
        std::uint64_t m_state;
    };


    /// MuTap's signal as a stream: a sine at `hz` whose level grows by `db_per_s` from `start_db` re a unit
    /// sine, over white noise of RMS `noise_rms`, from frame 0, by a rotation in double; from frame `at` of a
    /// step every frame is scaled by its gain. A stream, so no test holds more than a second of signal: the
    /// soft-float M4's heap is under 4 MB.
    class growing {
      public:
        growing(double hz, double start_db, double db_per_s, double noise_rms, std::uint64_t seed)
        : m_gen(seed)
        , m_c(std::cos(2.0 * k_pi * hz / k_fs))
        , m_s(std::sin(2.0 * k_pi * hz / k_fs))
        , m_g(std::pow(10.0, db_per_s / 20.0 / k_fs))
        , m_re(std::pow(10.0, start_db / 20.0))
        , m_noise(noise_rms * std::sqrt(3.0)) {}

        /// The same stream scaled by `gain` from frame `at`.
        growing& stepped(std::size_t at, double gain) {
            m_step_at = at;
            m_step    = gain;
            return *this;
        }

        /// Its next `n` frames.
        template <typename S>
        void fill(S* out, std::size_t n) {
            for (std::size_t i = 0; i < n; ++i) {
                const double v  = m_im + m_noise * m_gen.next();
                out[i]          = static_cast<S>(m_frame >= m_step_at ? v * m_step : v);
                const double r2 = (m_re * m_c - m_im * m_s) * m_g;
                const double i2 = (m_re * m_s + m_im * m_c) * m_g;
                m_re            = r2;
                m_im            = i2;
                ++m_frame;
            }
        }

      private:
        lcg_noise   m_gen;
        double      m_c;
        double      m_s;
        double      m_g;
        double      m_re;
        double      m_im = 0.0;
        double      m_noise;
        std::size_t m_frame   = 0;
        std::size_t m_step_at = std::numeric_limits<std::size_t>::max();
        double      m_step    = 1.0;
    };


    /// `n` frames of MuTap's signal.
    template <typename S>
    std::vector<S> growing_tone(double hz, double start_db, double db_per_s, double noise_rms, std::size_t n,
                                std::uint64_t seed) {
        std::vector<S> x(n);
        growing(hz, start_db, db_per_s, noise_rms, seed).fill(x.data(), n);
        return x;
    }


    /// MuTap's ceiling signal: white noise at -40 dB re 1 for `quiet` frames, then `over_db` above the
    /// ceiling.
    inline growing noise_then_loud(double ceiling_db, double over_db, std::size_t quiet, std::uint64_t seed) {
        return growing(1000.0, -200.0, 0.0, 0.01, seed)
            .stepped(quiet, std::pow(10.0, (ceiling_db + over_db) / 20.0) / 0.01);
    }


    template <typename S>
    using mono = howl_detector<S, 1>;


    /// The detector a spec asks for at 48 kHz; the test fails where the designer refuses it.
    template <typename S, std::size_t Ch = 1>
    howl_detector<S, Ch> made(const howl_detector_spec<S>& spec = {}) {
        const auto d = howl_detector<S, Ch>::from_spec(spec, static_cast<S>(k_fs));
        EXPECT_TRUE(d.has_value());
        return d ? *d : *howl_detector<S, Ch>::from_spec({}, static_cast<S>(k_fs));
    }


    /// A detector's state from reset, on the heap: 10 kB a channel in float.
    template <typename D>
    std::unique_ptr<typename D::state> rested(const D& d) {
        auto st = std::make_unique<typename D::state>();
        std::memset(st.get(), 0x5A, sizeof(typename D::state)); // reset reads none of it
        d.reset(*st);
        return st;
    }


    /// MuTap's detector at its defaults, the battery's carried copy, beside the stage.
    template <typename S>
    struct carried {
        using det = catenae_test::mutap_detector<S>;
        det                                  d;
        std::unique_ptr<typename det::state> st;

        explicit carried(bool level_catch = true)
        : d(*det::from_spec(spec(level_catch), static_cast<S>(k_fs), k_hop))
        , st(std::make_unique<typename det::state>()) {
            d.reset(*st);
        }

        /// MuTap's defaults, the level catch as asked: a function of its own, since Clang 21
        /// elides no copy of a lambda's named return in a template.
        static catenae_test::mutap_detector_spec<S> spec(bool level_catch) noexcept {
            catenae_test::mutap_detector_spec<S> s = catenae_test::mutap_detector_spec<S>::defaults();
            s.level_catch                          = level_catch;
            return s;
        }
    };


    /// The first hop each of the two detectors gives a verdict at, -1 for none, and its path.
    struct first_verdicts {
        long         stage   = -1;
        long         mutap   = -1;
        howl_trigger trigger = howl_trigger::none;
        howl_trigger mutaps  = howl_trigger::none;
        std::size_t  line    = 0;
    };


    /// The first verdict of each detector over at most `hops` hops of `source`.
    template <typename S>
    first_verdicts first_verdict(const mono<S>& d, carried<S>& m, growing source, std::size_t hops) {
        auto                 st = rested(d);
        first_verdicts       f;
        std::array<S, k_hop> x{};
        for (std::size_t h = 0; h < hops && (f.stage < 0 || f.mutap < 0); ++h) {
            source.fill(x.data(), k_hop);
            d.run(*st, x.data(), k_hop, 1);
            m.d.run(*m.st, x.data(), k_hop, 1);
            if (f.stage < 0 && d.verdict(*st)) {
                f.stage   = static_cast<long>(h);
                f.trigger = d.trigger(*st);
                f.line    = d.result(*st)[0].line_band;
            }
            if (f.mutap < 0 && m.d.verdict(*m.st)) {
                f.mutap  = static_cast<long>(h);
                f.mutaps = m.d.trigger(*m.st);
            }
        }
        return f;
    }


    /// Whether two values are the same bits.
    template <typename T>
    bool same(const T& a, const T& b) {
        return std::memcmp(&a, &b, sizeof(T)) == 0;
    }


    /// Whether two readings are the same, field by field and bit for bit.
    template <typename S>
    bool same_reading(const catenae::howl_reading<S>& a, const catenae::howl_reading<S>& b) {
        return a.trigger == b.trigger && a.tripped == b.tripped && a.peak_band == b.peak_band
               && a.line_band == b.line_band && same(a.prominence, b.prominence) && same(a.growth, b.growth)
               && same(a.rise, b.rise) && same(a.power, b.power) && same(a.level, b.level)
               && same(a.confidence, b.confidence);
    }


    /// Whether two runs' results are the same, one by one.
    template <typename R>
    ::testing::AssertionResult same_results(const std::vector<R>& a, const std::vector<R>& b) {
        if (a.size() != b.size()) {
            return ::testing::AssertionFailure() << a.size() << " results against " << b.size();
        }
        for (std::size_t i = 0; i < a.size(); ++i) {
            for (std::size_t c = 0; c < a[i].size(); ++c) {
                if (!same_reading(a[i][c], b[i][c])) {
                    return ::testing::AssertionFailure() << "result " << i << ", channel " << c << " differs";
                }
            }
        }
        return ::testing::AssertionSuccess();
    }


    /// Every result a detector gives over `x` in calls of exactly a hop.
    template <typename D>
    std::vector<typename D::result_type> by_hops(const D& d, const std::vector<typename D::value_type>& x) {
        constexpr std::size_t                per_hop = D::hop_frames * D::input_port::values_per_frame;
        auto                                 st      = rested(d);
        std::vector<typename D::result_type> out;
        for (std::size_t i = 0; i + per_hop <= x.size(); i += per_hop) {
            d.analyze(*st, catenae::span<const typename D::value_type>(x.data() + i, per_hop));
            out.push_back(d.result(*st));
        }
        return out;
    }


    template <typename S>
    class howl_detector_formats : public ::testing::Test {};
    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(howl_detector_formats, formats, ); // the empty name generator: Clang asks for it


    // MuTap's BlockPartitionDoesNotChangeTheReadouts, as the analyzer's contract: a result at every hop
    // whatever the calls, and `run()`, the guard's entry, the same.
    // @relation(CAT-HOWL-DETECTOR-001, scope=function)
    TYPED_TEST(howl_detector_formats, ItsResultsAreTheSameUnderAnySplit) {
        using sample = TypeParam;
        using det    = mono<sample>;
        static_assert(catenae::analyzer_traits<det>::opted_in && !catenae::analyzer_traits<det>::rests_at_zero,
                      "an analyzer reset by its configuration");
        static_assert(det::hop_frames == 64 && det::window_frames == 64 && det::bands == 32, "its defaults");
        const det  d   = made<sample>();
        const auto x   = growing_tone<sample>(1000.0, -40.0, 300.0, 0.05, 48000, 7);
        const auto ref = by_hops(d, x);
        ASSERT_EQ(ref.size(), x.size() / k_hop);
        EXPECT_TRUE(std::any_of(ref.begin(), ref.end(), [](const auto& r) { return r[0].tripped; }))
            << "the signal trips, so the comparison reaches a verdict";
        for (const std::size_t largest : {std::size_t{1}, std::size_t{7}, k_hop}) {
            EXPECT_TRUE(same_results(analyzer_test::results_of(d, x, largest, 19), ref)) << "calls to " << largest;
        }
        const auto whole = analyzer_test::results_of(d, x, 0, 0);
        ASSERT_EQ(whole.size(), 1u);
        EXPECT_TRUE(same_reading(whole[0][0], ref.back()[0]));
        auto st = rested(d);
        d.run(*st, x.data(), x.size(), 1);
        EXPECT_EQ(d.results_ready(*st), static_cast<std::uint32_t>(ref.size()));
        EXPECT_TRUE(same_reading(d.result(*st)[0], ref.back()[0]));
    }


    // @relation(CAT-HOWL-DETECTOR-002, scope=function)
    TYPED_TEST(howl_detector_formats, EachChannelIsItsOwn) {
        using sample            = TypeParam;
        const auto          two = made<sample, 2>();
        const auto          one = made<sample>();
        const auto          x0  = growing_tone<sample>(1000.0, -40.0, 300.0, 0.05, 24000, 7);
        std::vector<sample> x1(24000);
        noise_then_loud(-6.0, 1.0, 12000, 2).fill(x1.data(), x1.size());
        std::vector<sample> both(2 * x0.size());
        for (std::size_t i = 0; i < x0.size(); ++i) {
            both[2 * i]     = x0[i];
            both[2 * i + 1] = x1[i];
        }
        const auto got = by_hops(two, both);
        const auto r0  = by_hops(one, x0);
        const auto r1  = by_hops(one, x1);
        ASSERT_EQ(got.size(), r0.size());
        for (std::size_t i = 0; i < got.size(); ++i) {
            ASSERT_TRUE(same_reading(got[i][0], r0[i][0])) << "hop " << i;
            ASSERT_TRUE(same_reading(got[i][1], r1[i][0])) << "hop " << i;
        }
        auto st = rested(two);
        two.analyze(*st, catenae::span<const sample>(both));
        EXPECT_EQ(two.trigger(*st, 1), r1.back()[0].trigger);
        EXPECT_TRUE(same(two.power(*st, 0), r0.back()[0].power));
        EXPECT_TRUE(same(two.power(*st, 1), r1.back()[0].power));
    }


    // MuTap's BandsAreLogSpacedOverTheRange, read from the coefficients reset computes: each band's
    // centre, its gain there and its Q, against the spec.
    // @relation(CAT-HOWL-DETECTOR-003, scope=function)
    TYPED_TEST(howl_detector_formats, ItsResonatorsSitWhereTheSpecPutsThem) {
        using sample            = TypeParam;
        const auto  d           = made<sample>();
        const auto  st          = rested(d);
        const auto& ch          = st->channels[0];
        double      worst_hz    = 0.0;
        double      worst_gain  = 0.0;
        double      worst_q     = 0.0;
        double      worst_place = 0.0;
        for (std::size_t b = 0; b < 32; ++b) {
            const double a1     = static_cast<double>(ch.a1[b]);
            const double a2     = static_cast<double>(ch.a2[b]);
            const double g      = static_cast<double>(ch.g[b]);
            const double w      = std::acos(-a1 / (1.0 + a2));
            const double hz     = w * k_fs / (2.0 * k_pi);
            const double wanted = 150.0 * std::pow(16000.0 / 150.0, static_cast<double>(b) / 31.0);
            const double alpha  = (1.0 - a2) / (1.0 + a2);
            worst_hz            = std::max(worst_hz, std::abs(hz / wanted - 1.0));
            worst_gain          = std::max(worst_gain, std::abs(2.0 * g / (1.0 - a2) - 1.0));
            worst_q             = std::max(worst_q, std::abs(std::sin(w) / (2.0 * alpha) / 14.0 - 1.0));
            worst_place         = std::max(worst_place, std::abs(static_cast<double>(d.band_hz(b)) / wanted - 1.0));
        }
        std::printf("[ resonators ] %s: centre within %.3e, peak gain within %.3e, Q within %.3e of the spec's; "
                    "band_hz within %.3e\n",
                    sizeof(sample) == 4 ? "float" : "double", worst_hz, worst_gain, worst_q, worst_place);
        const double tol = sizeof(sample) == 4 ? 2e-4 : 1e-9;
        EXPECT_LT(worst_hz, tol);
        EXPECT_LT(worst_gain, tol);
        EXPECT_LT(worst_q, sizeof(sample) == 4 ? 2e-3 : 1e-8);
        EXPECT_LT(worst_place, sizeof(sample) == 4 ? 1e-5 : 1e-12);
    }


    // MuTap's RejectsBadConfigs, by status; and a table, checked.
    // @relation(CAT-HOWL-DETECTOR-004, scope=function)
    TYPED_TEST(howl_detector_formats, TheDesignerRefusesWhatMuTapRefuses) {
        using sample     = TypeParam;
        using det        = mono<sample>;
        using spec       = howl_detector_spec<sample>;
        using design     = catenae::howl_detector_design<sample>;
        const auto   fs  = static_cast<sample>(k_fs);
        const sample nan = std::numeric_limits<sample>::quiet_NaN();
        const sample inf = std::numeric_limits<sample>::infinity();
        const auto   why = [&](const spec& s) {
            const auto d = det::from_spec(s, fs);
            return d ? status{} : d.error();
        };
        EXPECT_EQ(why(spec{}), status{});
        EXPECT_EQ(det::from_spec(spec{}, sample(0)).error(), status::invalid_argument);
        EXPECT_EQ(det::from_spec(spec{}, inf).error(), status::invalid_argument);
        EXPECT_EQ(det::from_spec(spec{}, nan).error(), status::invalid_argument);
        EXPECT_EQ(design::from_spec(spec{}, fs, 0).error(), status::invalid_argument);
        EXPECT_EQ(why(spec{}.with_f_lo_hz(sample(0))), status::out_of_range);
        EXPECT_EQ(why(spec{}.with_f_hi_hz(sample(100))), status::out_of_range);
        EXPECT_EQ(why(spec{}.with_f_hi_hz(sample(24000))), status::out_of_range);
        EXPECT_EQ(why(spec{}.with_q(nan)), status::out_of_range);
        EXPECT_EQ(why(spec{}.with_attack(sample(0))), status::out_of_range);
        EXPECT_EQ(why(spec{}.with_release(sample(-1))), status::out_of_range);
        EXPECT_EQ(why(spec{}.with_loop_period(sample(0))), status::out_of_range);
        EXPECT_EQ(why(spec{}.with_program(sample(0))), status::out_of_range);
        EXPECT_EQ(why(spec{}.with_hold(sample(-0.1))), status::out_of_range);
        EXPECT_EQ(why(spec{}.with_growth_window(sample(0.003))), status::out_of_range) << "under 3 hops";
        EXPECT_EQ(why(spec{}.with_prominence_db(inf)), status::out_of_range);
        EXPECT_EQ(why(spec{}.with_rise_db(nan)), status::out_of_range);
        EXPECT_EQ(why(spec{}.with_ceiling_db(nan)), status::out_of_range);
        EXPECT_EQ(why(spec{}.with_linearity_db(sample(-1))), status::out_of_range);
        EXPECT_EQ(why(spec{}.with_hold(sample(0))), status{}) << "a hold of 0 is a verdict's hop alone";
        // A window past the type's 64 slots: the design is made, the detector refused.
        EXPECT_TRUE(design::from_spec(spec{}.with_growth_window(sample(1)), fs, k_hop).has_value());
        EXPECT_EQ(why(spec{}.with_growth_window(sample(1))), status::out_of_range);
        EXPECT_TRUE(
            (howl_detector<sample, 1, 32, 64, 750>::from_spec(spec{}.with_growth_window(sample(1)), fs).has_value()));

        // A table: the design's own numbers are one; each out of its range reaches the handler.
        const auto good = design::from_spec(spec{}, fs, k_hop)->numbers();
        EXPECT_TRUE(same(det::from_table(good).design().numbers().growth_per_hop, good.growth_per_hop));
        const auto rejects = [](auto n) {
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(det::from_table(n)));
        };
        auto n = good;
        n.hop  = 32u;
        rejects(n);
        n       = good;
        n.slots = 65u;
        rejects(n);
        n       = good;
        n.slots = 2u;
        rejects(n);
        n   = good;
        n.q = sample(0);
        rejects(n);
        n        = good;
        n.attack = sample(1);
        rejects(n);
        n              = good;
        n.high_octaves = sample(0);
        rejects(n);
        n             = good;
        n.low_octaves = n.high_octaves;
        rejects(n);
        n      = good;
        n.rate = nan;
        rejects(n);
        n           = good;
        n.linearity = sample(-1);
        rejects(n);
    }


    // A table makes a constant.
    // @relation(CAT-HOWL-DETECTOR-004, scope=function)
    TEST(howl_detector, ATableMakesAConstant) {
        using det = mono<float>;
        constexpr catenae::howl_detector_numbers<float> table{
            48000.0f, 64u,    -7.3219f, -0.5850f, 14.0f,   0.99584f, 0.99958f, 16u,       480.0f, 0.3f,     0.04f,
            7.9433f,  144.0f, 20.0f,    true,     0.2512f, 316.23f,  7.9433f,  3.333e-4f, 150u,   0.99335f, 0.99834f};
        constexpr det constant = det::from_table(table);
        static_assert(constant.design().numbers().slots == 16u, "a table that is in its ranges makes a constant");
        const auto st = rested(constant);
        EXPECT_EQ(constant.results_ready(*st), 0u);
    }


    // MuTap's SteadyToneIsProminentButNotAHowl: a 1 kHz tone at -20 dB over white noise at -60 dB for ten
    // seconds. Its prominence is what a pure line reaches in this bank, the other bands' skirts setting
    // the mean it is measured over.
    // @relation(CAT-HOWL-DETECTOR-005, scope=function)
    TYPED_TEST(howl_detector_formats, ASteadyToneIsProminentButNoHowl) {
        using sample                 = TypeParam;
        const auto                d  = made<sample>();
        auto                      st = rested(d);
        carried<sample>           m;
        growing                   source(1000.0, -20.0, 0.0, 1e-3, 11);
        std::array<sample, k_hop> x{};
        double                    prom    = 0.0;
        double                    prom_mu = 0.0;
        double                    rise    = 0.0;
        bool                      any     = false;
        bool                      any_mu  = false;
        for (std::size_t h = 0; h < 7500; ++h) {
            source.fill(x.data(), k_hop);
            d.run(*st, x.data(), k_hop, 1);
            m.d.run(*m.st, x.data(), k_hop, 1);
            const auto r = d.result(*st)[0];
            prom         = std::max(prom, static_cast<double>(mono<sample>::amplitude_db(r.prominence)));
            prom_mu      = std::max(prom_mu, static_cast<double>(m.st->prominence));
            rise         = std::max(rise, static_cast<double>(r.rise));
            any          = any || d.verdict(*st);
            any_mu       = any_mu || m.d.verdict(*m.st);
        }
        std::printf("[ steady tone ] most prominent %.3f dB (MuTap's %.3f), largest rise %.4f dB, peak %.1f Hz\n", prom,
                    prom_mu, rise, static_cast<double>(d.band_hz(d.peak_band(*st))));
        EXPECT_FALSE(any);
        EXPECT_FALSE(any_mu);
        EXPECT_GT(prom, 19.0);
        EXPECT_LT(rise, 20.0);
    }


    // MuTap's GrowingToneTripsOnTheGrowthPath: a tone growing at 60, 100 and 600 dB/s from -50 dB over
    // white noise at -30 dB, the level catch off, is caught by growth alone, sooner the faster it grows,
    // at the hop MuTap's detector catches it. At the 10 ms loop 60 dB/s is 0.6 dB a pass, twice the
    // spec's growth; a pure line's prominence tops out near 20.5 dB here, so it qualifies only from
    // about 10 dB over the noise.
    // @relation(CAT-HOWL-DETECTOR-006, CAT-HOWL-DETECTOR-010, scope=function)
    TYPED_TEST(howl_detector_formats, AGrowingToneTripsOnTheGrowthPathAsMuTapsDoes) {
        using sample = TypeParam;
        struct row {
            double db_per_s;
            long   at_most; // MuTap's limit, about 10 % over its measured hop
        };
        const auto d = made<sample>(howl_detector_spec<sample>{}.with_level_catch(false));
        for (const row r : {row{60.0, 740}, row{100.0, 445}, row{600.0, 80}}) {
            carried<sample> m(false);
            const auto      f = first_verdict(d, m, growing(1006.84, -50.0, r.db_per_s, 0.0316, 1), 4500);
            std::printf("[ growth ] %.0f dB/s: a verdict at hop %ld (%.1f ms; MuTap's at %ld), the line at %.1f Hz\n",
                        r.db_per_s, f.stage, static_cast<double>(f.stage) * 64.0 / 48.0, f.mutap,
                        static_cast<double>(d.band_hz(f.line)));
            ASSERT_GE(f.stage, 0) << r.db_per_s;
            EXPECT_EQ(f.trigger, howl_trigger::growth) << r.db_per_s;
            EXPECT_EQ(f.stage, f.mutap) << r.db_per_s;
            EXPECT_EQ(f.mutaps, howl_trigger::growth) << r.db_per_s;
            EXPECT_LE(f.stage, r.at_most) << r.db_per_s;
        }
    }


    // MuTap's CeilingTripsOnLevelAlone: white noise 1 dB over the ceiling after a second at -40 dB trips
    // the ceiling whatever its spectrum, at MuTap's hop.
    // @relation(CAT-HOWL-DETECTOR-007, scope=function)
    TYPED_TEST(howl_detector_formats, TheCeilingTripsOnLevelAlone) {
        using sample      = TypeParam;
        const auto      d = made<sample>();
        carried<sample> m;
        const auto      f = first_verdict(d, m, noise_then_loud(-6.0, 1.0, 48000, 2), 1500);
        EXPECT_EQ(f.stage, 750);
        EXPECT_EQ(f.mutap, 750);
        EXPECT_EQ(f.trigger, howl_trigger::ceiling);
        EXPECT_EQ(f.mutaps, howl_trigger::ceiling);
        // With the level catch off the same signal trips nothing.
        const auto      off = made<sample>(howl_detector_spec<sample>{}.with_level_catch(false));
        carried<sample> unused(false);
        EXPECT_LT(first_verdict(off, unused, noise_then_loud(-6.0, 1.0, 48000, 2), 1500).stage, 0);
    }


    // The level path, which MuTap's battery does not reach alone: a tone 30 dB over the programme level it
    // held for three seconds, below the ceiling, prominent as a pure line is, trips it on the hop the power
    // steps; MuTap's detector trips on the same hop.
    // @relation(CAT-HOWL-DETECTOR-007, scope=function)
    TYPED_TEST(howl_detector_formats, ALevelOverTheProgrammeTripsOnProminence) {
        using sample                = TypeParam;
        constexpr std::size_t quiet = 48000 * 3;
        const auto            d     = made<sample>();
        carried<sample>       m;
        const auto            step = growing(1000.0, -40.0, 0.0, 1e-4, 3).stepped(quiet, std::pow(10.0, 1.5));
        const auto            f    = first_verdict(d, m, step, quiet / k_hop + 750);
        ASSERT_GE(f.stage, 0);
        auto                      st     = rested(d);
        auto                      source = step;
        std::array<sample, k_hop> x{};
        for (long h = 0; h <= f.stage; ++h) {
            source.fill(x.data(), k_hop);
            d.run(*st, x.data(), k_hop, 1);
        }
        const auto r = d.result(*st)[0];
        std::printf("[ level ] a verdict at hop %ld (MuTap's at %ld), the step at hop %zu: the power %.2f dB over "
                    "the programme, the peak %.2f dB prominent\n",
                    f.stage, f.mutap, quiet / k_hop, static_cast<double>(mono<sample>::power_db(r.level)),
                    static_cast<double>(mono<sample>::amplitude_db(r.prominence)));
        EXPECT_EQ(f.trigger, howl_trigger::level);
        EXPECT_EQ(f.mutaps, howl_trigger::level);
        EXPECT_EQ(f.stage, f.mutap);
        EXPECT_GE(f.stage, static_cast<long>(quiet / k_hop));
        EXPECT_LE(f.stage, static_cast<long>(quiet / k_hop) + 8);
        EXPECT_TRUE(d.caught(*st));
        // Gated on prominence: the same step in white noise, the ceiling out of reach, is no howl.
        const auto      off = made<sample>(howl_detector_spec<sample>{}.with_ceiling_db(sample(20)));
        carried<sample> unused;
        const auto      noise = growing(1000.0, -200.0, 0.0, 0.01, 5).stepped(quiet, std::pow(10.0, 1.5));
        EXPECT_LT(first_verdict(off, unused, noise, quiet / k_hop + 750).stage, 0);
    }


    // MuTap's TripHoldsForHoldSeconds: a trip holds the hold after its cause, and the confidence follows
    // the verdict up over the hold and down over four.
    // @relation(CAT-HOWL-DETECTOR-008, scope=function)
    TYPED_TEST(howl_detector_formats, AVerdictHoldsAndTheConfidenceFollows) {
        using sample    = TypeParam;
        const auto   d  = made<sample>();
        auto         st = rested(d);
        auto         x  = growing_tone<sample>(1000.0, -200.0, 0.0, 0.01, 48000, 4);
        const double up = std::pow(10.0, (-6.0 + 3.0) / 20.0);
        for (std::size_t i = 0; i < 100 * k_hop; ++i) {
            x[i] = static_cast<sample>(static_cast<double>(x[i]) * up / 0.01); // 100 loud hops
        }
        const long hold         = std::lround(0.2 * 750.0);
        long       last_tripped = -1;
        sample     at_end       = sample(0);
        for (std::size_t i = 0; i < x.size(); i += k_hop) {
            d.run(*st, &x[i], k_hop, 1);
            const auto r = d.result(*st)[0];
            if (r.tripped) {
                last_tripped = static_cast<long>(i / k_hop);
            }
            if (i / k_hop == 99) {
                at_end = r.confidence;
                EXPECT_TRUE(d.verdict(*st));
            }
        }
        EXPECT_EQ(d.design().numbers().hold_hops, 150u);
        EXPECT_EQ(last_tripped, 99 + hold);
        EXPECT_NEAR(static_cast<double>(at_end), 1.0 - std::exp(-100.0 / 150.0), 1e-3);
        EXPECT_LT(d.result(*st)[0].confidence, at_end);
    }


    // MuTap's SilenceAfterSignalStaysNormal: the resonators' bias and the envelopes' floor keep every
    // state normal in digital silence, and every reading finite.
    // @relation(CAT-HOWL-DETECTOR-009, scope=function)
    TYPED_TEST(howl_detector_formats, SilenceAfterASignalStaysNormal) {
        using sample  = TypeParam;
        const auto d  = made<sample>();
        auto       st = rested(d);
        const auto x  = growing_tone<sample>(1000.0, -10.0, 0.0, 0.1, 48000, 3);
        d.run(*st, x.data(), x.size(), 1);
        const std::array<sample, k_hop> zeros{};
        for (std::size_t h = 0; h < 7500; ++h) {
            d.run(*st, zeros.data(), k_hop, 1);
        }
        for (std::size_t b = 0; b < 32; ++b) {
            const sample l = d.band_level(*st, b);
            EXPECT_TRUE(std::isfinite(l)) << b;
            EXPECT_GE(l, sample(1e-20)) << b;
            EXPECT_EQ(std::fpclassify(st->channels[0].w1[b]), FP_NORMAL) << b;
        }
        const auto r = d.result(*st)[0];
        EXPECT_TRUE(std::isfinite(r.prominence) && std::isfinite(r.growth) && std::isfinite(r.level));
        EXPECT_GE(r.power, sample(1e-30));
        EXPECT_FALSE(r.tripped);
    }


    // MuTap's ResetRestoresTheConstructedState.
    // @relation(CAT-HOWL-DETECTOR-009, scope=function)
    TYPED_TEST(howl_detector_formats, ResetRestoresItsRest) {
        using sample     = TypeParam;
        const auto d     = made<sample>();
        const auto x     = growing_tone<sample>(1500.0, -40.0, 300.0, 0.05, 48000, 5);
        const auto fresh = by_hops(d, x);
        auto       used  = rested(d);
        d.run(*used, x.data(), x.size(), 1);
        EXPECT_TRUE(d.result(*used)[0].tripped);
        d.reset(*used);
        EXPECT_FALSE(d.result(*used)[0].tripped);
        EXPECT_EQ(d.results_ready(*used), 0u);
        std::vector<typename mono<sample>::result_type> again;
        for (std::size_t i = 0; i + k_hop <= x.size(); i += k_hop) {
            d.run(*used, &x[i], k_hop, 1);
            again.push_back(d.result(*used));
        }
        EXPECT_TRUE(same_results(again, fresh));
    }


    // The loop the guard writes into its detector: the growth a hop follows it.
    // @relation(CAT-HOWL-DETECTOR-009, scope=function)
    TYPED_TEST(howl_detector_formats, TheLoopPeriodSetsTheGrowthAHop) {
        using sample  = TypeParam;
        const auto d  = made<sample>();
        const auto n  = d.design().numbers();
        const auto at = d.with_loop_period(240u).design().numbers();
        EXPECT_EQ(n.loop_frames, sample(480));
        EXPECT_EQ(at.loop_frames, sample(240));
        EXPECT_NEAR(static_cast<double>(n.growth_per_hop), 0.3 * 64.0 / 480.0, 1e-6);
        EXPECT_NEAR(static_cast<double>(at.growth_per_hop), 0.3 * 64.0 / 240.0, 1e-6);
        // A loop of 240 frames is a spec's 5 ms bit for bit, as MuTap's is: both go through seconds.
        const auto same_spec = made<sample>(howl_detector_spec<sample>{}.with_loop_period(sample(0.005)));
        EXPECT_EQ(same_spec.design().numbers().growth_per_hop, at.growth_per_hop);
        EXPECT_EQ(same_spec.design().numbers().loop_frames, at.loop_frames);
        EXPECT_EQ(
            made<sample>(howl_detector_spec<sample>{}.with_loop_period(sample(0.02))).design().numbers().growth_per_hop,
            d.with_loop_period(960u).design().numbers().growth_per_hop);
        // The faster loop asks twice the growth a hop: the 60 dB/s tone trips later or not at all.
        carried<sample> unused(false);
        const auto slow   = made<sample>(howl_detector_spec<sample>{}.with_level_catch(false)).with_loop_period(240u);
        const long at_hop = first_verdict(slow, unused, growing(1006.84, -50.0, 60.0, 0.0316, 1), 4500).stage;
        std::printf("[ loop ] at a 5 ms loop the 60 dB/s tone's growth verdict is at hop %ld\n", at_hop);
        EXPECT_TRUE(at_hop < 0 || at_hop > 673);
    }


    // MuTap's FloatTracksDoubleOnALoopBornHowl, a canary on every leg as it was MuTap's: a howl born in a loop
    // through a band-limited room of 256 taps (seed 7) at a forward delay of 480 frames, the loop 1 dB over its
    // stable gain, -6.1224 dB, the voiced near end (seed 1). The loop runs in double and both detectors read
    // its residual; the growth path fires before the residual reaches 40 dB over full scale, in either format
    // at the same hop.
    // @relation(CAT-HOWL-DETECTOR-011, scope=function)
    TEST(howl_detector, FloatTracksDoubleOnALoopBornHowl) {
        const auto                          path = cn::band_limited(cn::random_decaying_rir<double>(256, 7));
        cn::closed_loop_sim<double>::config lc;
        lc.feedback_path   = path;
        lc.hop_size        = k_hop;
        lc.forward_delay   = 480;
        lc.forward_gain_db = -6.1224 + 1.0;
        cn::closed_loop_sim<double> sim(lc);
        const auto                  v  = cn::voiced_near_end<double>(k_hop * 1000, 1, 160);
        const auto                  dd = made<double>();
        const auto                  df = made<float>();
        auto                        sd = rested(dd);
        auto                        sf = rested(df);
        std::array<float, k_hop>    ef{};
        long                        rule = -1;
        long                        gd   = -1;
        long                        gf   = -1;
        double                      diff = 0.0;
        for (std::size_t b = 0; b < 1000 && (rule < 0 || gd < 0 || gf < 0); ++b) {
            const double r = sim.step(&v[b * k_hop], static_cast<cn::open_loop*>(nullptr));
            const auto&  e = sim.error_hop();
            dd.run(*sd, e.data(), k_hop, 1);
            for (std::size_t i = 0; i < k_hop; ++i) {
                ef[i] = static_cast<float>(e[i]);
            }
            df.run(*sf, ef.data(), k_hop, 1);
            const double rd = dd.result(*sd)[0].rise;
            const double rf = static_cast<double>(df.result(*sf)[0].rise);
            diff            = std::max(diff, std::abs(rf - rd));
            if (rule < 0 && r >= 100.0) {
                rule = static_cast<long>(b);
            }
            if (gd < 0 && rd >= 20.0) {
                gd = static_cast<long>(b);
            }
            if (gf < 0 && rf >= 20.0) {
                gf = static_cast<long>(b);
            }
        }
        std::printf("[ canary ] the 40 dB rule at hop %ld, the growth path at hop %ld (double) and %ld (float), "
                    "the rises within %.4f dB\n",
                    rule, gd, gf, diff);
        ASSERT_GE(rule, 0);
        ASSERT_GE(gd, 0);
        ASSERT_GE(gf, 0);
        EXPECT_LT(gd, rule);
        EXPECT_LT(gf, rule);
        EXPECT_LE(std::abs(gf - gd), 2);
        EXPECT_LT(diff, 0.5);
    }


    // MuTap's RtContract: what runs on the audio path cannot throw.
    // @relation(CAT-HOWL-DETECTOR-001, scope=function)
    TEST(howl_detector, ItsEntryPointsAreNoexcept) {
        using det = mono<float>;
        using st  = det::state;
        static_assert(noexcept(std::declval<const det&>().run(std::declval<st&>(), nullptr, 0, 1)), "run");
        static_assert(noexcept(std::declval<const det&>().analyze(std::declval<st&>(), catenae::span<const float>{})),
                      "analyze");
        static_assert(noexcept(std::declval<const det&>().reset(std::declval<st&>())), "reset");
        static_assert(noexcept(std::declval<const det&>().result(std::declval<const st&>())), "result");
        static_assert(std::is_trivially_copyable<det>::value, "a configuration");
        SUCCEED();
    }

} // namespace
