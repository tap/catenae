/// @file test_svf.cpp
/// @brief svf's contract (include/catenae/svf.h): the steady stage, its ramp to a new design,
/// and what moving the design does to its states.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/check.h"
#include "catenae/compiler.h"
#include "catenae/gain.h"
#include "catenae/svf.h"
#include "catenae/svf_design.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/floating_point.h"
#include "catenae_test/harness.h"
#include "svf_reference.h"

namespace {

    using catenae::status;
    using catenae::svf_response;
    using svf_reference::butter;
    using svf_reference::made;
    using svf_reference::pi;
    using svf_reference::spec;

    template <typename T>
    class svf_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(svf_formats, formats, );

    template <typename S>
    constexpr bool is_double = std::is_same<S, double>::value;

    template <typename A, typename B>
    bool same_bytes(const A& a, const B& b) {
        return sizeof(A) == sizeof(B) && std::memcmp(&a, &b, sizeof(A)) == 0;
    }

    template <typename S>
    std::vector<S> noise(std::size_t values, std::uint32_t seed, double level = 0.5) {
        catenae_test::signal s(seed);
        std::vector<S>       v(values);
        for (S& x : v) {
            x = static_cast<S>(level * static_cast<double>(s.next<float>()));
        }
        return v;
    }

    /// A stage with its state: what a test drives a frame or a buffer at a time.
    template <typename S, std::size_t Ch, std::size_t Sections>
    struct rig {
        using stage_t  = catenae::svf<S, Ch, Sections>;
        using design_t = catenae::svf_design<S, Sections>;

        stage_t                 stage;
        typename stage_t::state st{};
        catenae::no_workspace   ws{};

        explicit rig(const design_t& d)
        : stage(d) {
            stage.reset(st);
        }

        /// `frames` frames of `in` from `from`, appended to `out`.
        void run(const std::vector<S>& in, std::size_t from, std::size_t frames, std::vector<S>& out) {
            const std::size_t at = out.size();
            out.resize(at + frames * Ch);
            const std::size_t wrote = stage.run(st, ws, catenae::span<const S>(in.data() + from * Ch, frames * Ch),
                                                catenae::span<S>(out.data() + at, frames * Ch));
            EXPECT_EQ(wrote, frames);
        }

        std::vector<S> run(const std::vector<S>& in) {
            std::vector<S>    out(in.size());
            const std::size_t wrote = stage.run(st, ws, catenae::span<const S>(in), catenae::span<S>(out));
            EXPECT_EQ(wrote, in.size() / Ch);
            return out;
        }
    };

    // The steady stage meets the stage contract.
    //
    // @relation(CAT-SVF-001, scope=function)
    TYPED_TEST(svf_formats, TheSteadyStageMeetsTheStageContract) {
        using sample = TypeParam;
        using one    = catenae::svf<sample, 2, 1>;
        using two    = catenae::svf<sample, 3, 2>;
        using four   = catenae::svf<sample, 1, 4>;
        static_assert(catenae::stage_traits<one>::opted_in && catenae::stage_traits<four>::opted_in, "a stage");
        static_assert(one::is_in_place && !one::has_exact_latency, "in place; a recursion's delay is not one number");
        static_assert(catenae::stage_traits<one>::input_group == 1, "frame by frame");
        static_assert(std::is_trivially_copyable<one>::value && std::is_trivially_copyable<typename four::state>::value,
                      "a constant and plain storage");
        static_assert(std::is_same<typename one::workspace, catenae::no_workspace>::value, "no workspace");
        const one  a(made<sample, 1>(spec<sample>(svf_response::lowpass, 0.1, 2.0)));
        const two  b(made<sample, 2>(spec<sample>(svf_response::bandpass, 0.02, 1.0, 0.0, 0.0, 0.5)));
        const four c(made<sample, 4>(spec<sample>(svf_response::highpass, 0.2, 1.0, 0.0, 0.0, 0.9)));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(a));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(b));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(c));
        EXPECT_TRUE(catenae_test::counts_are_exact(a));
        EXPECT_TRUE(catenae_test::counts_are_exact(c));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(a, true));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(b, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(a));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(b));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(c));
        // It reports its design's numbers, and in a chain its latency is added as it is.
        EXPECT_EQ(a.latency().nominal, a.design().latency().nominal);
        EXPECT_EQ(a.latency().deviation, a.design().latency().deviation);
        EXPECT_EQ(c.tail_frames(), c.design().tail_frames());
        EXPECT_EQ(c.practical_tail_frames(), c.design().practical_tail_frames());
        EXPECT_TRUE(same_bytes(c.flush_residue(), c.design().flush_residue()));
        const auto strip = catenae::chain(a) | catenae::gain<sample, 2>{sample(0.5), 0};
        EXPECT_EQ(strip.latency().nominal, a.latency().nominal);
        // In place and apart are the same bits.
        const std::vector<sample> in = noise<sample>(512, 3);
        rig<sample, 2, 1>         apart(a.design());
        rig<sample, 2, 1>         within(a.design());
        const std::vector<sample> out    = apart.run(in);
        std::vector<sample>       buffer = in;
        static_cast<void>(
            within.stage.run(within.st, within.ws, catenae::span<const sample>(buffer), catenae::span<sample>(buffer)));
        EXPECT_TRUE(catenae_test::bit_equal(out, buffer));
    }

    // A frame is Simper's second listing, bit for bit, with contraction off.
    //
    // @relation(CAT-SVF-002, scope=function)
    TYPED_TEST(svf_formats, AFrameIsTheKernelOfItsCard) {
        using sample                 = TypeParam;
        const std::vector<sample> in = noise<sample>(777, 11);
        for (const svf_response r : svf_reference::every_response) {
            for (const double f : {0.0007, 0.03, 0.31, 0.49}) {
                const double              gain = svf_reference::reads_gain(r) ? -7.0 : 0.0;
                const auto                d    = made<sample>(spec<sample>(r, f, 3.0, gain, 0.6));
                rig<sample, 1, 1>         mine(d);
                const std::vector<sample> out = mine.run(in);
                std::array<sample, 2>     ic{};
                std::vector<sample>       want(in.size());
                for (std::size_t n = 0; n < in.size(); ++n) {
                    want[n] = svf_reference::frame(d.rows()[0], d.derived()[0][0], d.derived()[0][1], ic, in[n]);
                }
                EXPECT_TRUE(catenae_test::bit_equal(out, want)) << svf_reference::name_of(r) << " at " << f;
                EXPECT_TRUE(same_bytes(mine.st.ic[0][0], ic)) << "the states are ic1 and ic2";
            }
        }
        // The words a frame derives are a1 = 1 / (1 + g (g + k)) and a2 = g a1.
        const auto   d  = made<sample>(spec<sample>(svf_response::lowpass, 0.1, 2.0));
        const sample g  = d.rows()[0][0];
        const sample k  = d.rows()[0][1];
        const sample a1 = sample{1} / (sample{1} + g * (g + k));
        EXPECT_EQ(d.derived()[0][0], a1);
        EXPECT_EQ(d.derived()[0][1], g * a1);
    }

    // Channels are independent: each is the mono stage over its own values.
    //
    // @relation(CAT-SVF-003, scope=function)
    TYPED_TEST(svf_formats, ChannelsAreIndependent) {
        using sample                     = TypeParam;
        constexpr std::size_t     frames = 500;
        const auto                d      = made<sample, 2>(spec<sample>(svf_response::peak, 0.04, 1.0, 0.0, 0.0, 0.7));
        const std::vector<sample> in     = noise<sample>(frames * 3, 17);
        rig<sample, 3, 2>         wide(d);
        const std::vector<sample> out = wide.run(in);
        for (std::size_t c = 0; c < 3; ++c) {
            std::vector<sample> mono(frames);
            for (std::size_t n = 0; n < frames; ++n) {
                mono[n] = in[n * 3 + c];
            }
            rig<sample, 1, 2>         one(d);
            const std::vector<sample> want = one.run(mono);
            for (std::size_t n = 0; n < frames; ++n) {
                ASSERT_TRUE(same_bytes(out[n * 3 + c], want[n])) << "channel " << c << ", frame " << n;
            }
        }
    }

    // A cascade is its sections in series.
    //
    // @relation(CAT-SVF-004, scope=function)
    TYPED_TEST(svf_formats, ACascadeIsItsSectionsInSeries) {
        using sample                 = TypeParam;
        using single                 = catenae::svf_design<sample, 1>;
        const auto                d  = made<sample, 4>(spec<sample>(svf_response::lowpass, 0.06, 1.0, 0.0, 0.0, 0.8));
        const std::vector<sample> in = noise<sample>(900, 23);
        rig<sample, 1, 4>         whole(d);
        const std::vector<sample> out     = whole.run(in);
        std::vector<sample>       through = in;
        for (std::size_t s = 0; s < 4; ++s) {
            rig<sample, 1, 1> section(single::from_table({{d.rows()[s]}}, d.numbers()));
            EXPECT_TRUE(same_bytes(section.stage.design().derived()[0], d.derived()[s])) << "the same a1 and a2";
            through = section.run(through);
        }
        EXPECT_TRUE(catenae_test::bit_equal(out, through));
    }

    /// The settled value of a step of `level` through a mono stage, in dB re the step.
    template <typename Stage>
    double settled_db(const Stage& stage, double f, double level) {
        using sample = typename Stage::input_port::value_type;
        typename Stage::state st{};
        catenae::no_workspace ws{};
        catenae::stage_traits<Stage>::reset(stage, st);
        const auto          frames = static_cast<std::size_t>(40.0 / f);
        std::vector<sample> x(frames, static_cast<sample>(level));
        static_cast<void>(stage.run(st, ws, catenae::span<const sample>(x), catenae::span<sample>(x)));
        double mean = 0.0;
        for (std::size_t n = frames - frames / 8; n < frames; ++n) {
            mean += static_cast<double>(x[n]);
        }
        mean /= static_cast<double>(frames / 8);
        return 20.0 * std::log10(std::fabs(mean) / level);
    }

    // A low-pass settles on a step at unity down to its format's lowest corner, at any level:
    // the form's gain at DC is exact whatever g rounds to, where a direct form's is a sum of
    // nearly cancelling coefficients. It prints both.
    //
    // @relation(CAT-SVF-005, scope=function)
    TEST(svf, ALowPassSettlesOnAStepDownToItsLowestCorner) {
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<double> corners = {1e-2}; // a step at 1e-4 is 400,000 frames a level
#else
        const std::vector<double> corners = {1e-4, 2e-4, 1e-3, 1e-2};
#endif
        std::printf("the settled gain in dB of an order-2 Butterworth low-pass from a step, in float:\n");
        std::printf("  corner     level   svf        biquad     svf of four sections\n");
        double                worst = 0.0;
        std::array<double, 3> lowest_biquad{};
        for (const double f : corners) {
            const catenae::svf<float, 1, 1> one(made<float>(spec<float>(svf_response::lowpass, f)));
            const catenae::svf<float, 1, 4> four(made<float, 4>(spec<float>(svf_response::lowpass, f)));
            const auto direct = catenae::butterworth_design<float, 2>::from_spec(catenae::butterworth_spec{f});
            ASSERT_TRUE(direct.has_value());
            const catenae::butterworth<float, 1, 2> other(*direct);
            const bool                              first = std::fabs(f - corners.front()) < 1e-12;
            std::size_t                             i     = 0;
            for (const double db : {0.0, -40.0, -80.0}) {
                const double level  = std::pow(10.0, db / 20.0);
                const double mine   = settled_db(one, f, level);
                const double wide   = settled_db(four, f, level);
                const double biquad = settled_db(other, f, level);
                std::printf("  %-9.0e  %5.0f   %+9.5f  %+9.5f  %+9.5f\n", f, db, mine, biquad, wide);
                EXPECT_LE(std::fabs(mine), 0.00065) << f << " at " << db;
                EXPECT_LE(std::fabs(wide), 0.0030) << f << " at " << db;
                worst = std::max(worst, std::fabs(mine));
                if (first) {
                    lowest_biquad[i] = biquad;
                }
                ++i;
            }
        }
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figures: one section within 0.00065 dB at worst, and biquad's 1.16,
        // -0.98 and -3.13 dB off at 1e-4, each to its last digit.
        EXPECT_NEAR(worst, 0.00065, 0.000005);
        EXPECT_NEAR(lowest_biquad[0], 1.16, 0.005);
        EXPECT_NEAR(lowest_biquad[1], -0.98, 0.005);
        EXPECT_NEAR(lowest_biquad[2], -3.13, 0.005);
#else
        static_cast<void>(worst);
        static_cast<void>(lowest_biquad);
#endif
#if !defined(CATENAE_TEST_EMULATED)
        const catenae::svf<double, 1, 1> in_double(made<double>(spec<double>(svf_response::lowpass, 1e-5)));
        EXPECT_LE(std::fabs(settled_db(in_double, 1e-5, 1e-4)), 1e-9);
#endif
    }

    /// The gain in dB of a tone at a quarter of the corner, `under_db` below a DC of 0.5 it
    /// rides on, through a low-pass at `f`: by correlation over the second half.
    template <typename S>
    double riding_tone_db(double f, double under_db, std::size_t frames) {
        const double   amplitude = 0.5 * std::pow(10.0, under_db / 20.0);
        const double   omega     = 2.0 * pi * (f / 4.0);
        std::vector<S> x(frames);
        for (std::size_t n = 0; n < frames; ++n) {
            x[n] = static_cast<S>(0.5 + amplitude * std::sin(omega * static_cast<double>(n)));
        }
        rig<S, 1, 1>         low(made<S>(spec<S>(svf_response::lowpass, f)));
        const std::vector<S> y    = low.run(x);
        double               mean = 0.0;
        for (std::size_t n = frames / 2; n < frames; ++n) {
            mean += static_cast<double>(y[n]);
        }
        mean /= static_cast<double>(frames - frames / 2);
        double c = 0.0;
        double s = 0.0;
        for (std::size_t n = frames / 2; n < frames; ++n) {
            const double v = static_cast<double>(y[n]) - mean;
            c += v * std::cos(omega * static_cast<double>(n));
            s += v * std::sin(omega * static_cast<double>(n));
        }
        const double got = 2.0 * std::hypot(c, s) / static_cast<double>(frames - frames / 2);
        return got > 0.0 ? 20.0 * std::log10(got / amplitude) : -400.0;
    }

    // A float stage has a dead band beneath a large signal: an integrator's step below half the
    // last bit of what it is added to is lost, so a small tone riding on a DC comes out low,
    // and far enough under it does not come out. A limit; this prints its table.
    //
    // @relation(CAT-SVF-006, scope=function)
    TEST(svf, AFloatStageHasADeadBandBeneathALargeSignal) {
#if defined(CATENAE_TEST_EMULATED)
        const double low_by = riding_tone_db<double>(1e-3, -80.0, 24000) - riding_tone_db<float>(1e-3, -80.0, 24000);
        EXPECT_GT(low_by, 0.2);
#else
        std::printf("a tone at a quarter of the corner riding on a DC of 0.5, through a low-pass: dB below what the "
                    "double stage gives\n");
        std::printf("  corner   tone under the DC by:  40 dB     60 dB     80 dB    100 dB\n");
        std::array<std::array<double, 4>, 2> low_by{};
        const std::array<double, 2>          corners = {1e-3, 1e-4};
        const std::array<std::size_t, 2>     frames  = {60000, 400000};
        for (std::size_t i = 0; i < 2; ++i) {
            for (std::size_t j = 0; j < 4; ++j) {
                const double under = -40.0 - 20.0 * static_cast<double>(j);
                low_by[i][j]       = riding_tone_db<double>(corners[i], under, frames[i])
                               - riding_tone_db<float>(corners[i], under, frames[i]);
            }
            std::printf("  %-6.0e                        %8.3f  %8.3f  %8.3f  %8.3f\n", corners[i], low_by[i][0],
                        low_by[i][1], low_by[i][2], low_by[i][3]);
        }
        // Measured on the hosted Linux leg, the table the card's requirement quotes: at 1e-3 the
        // tone is 0.000, 0.002 and 0.858 dB low at 40, 60 and 80 dB under, and gone at 100; at
        // 1e-4, 0.002 and 0.810 dB low at 40 and 60, and gone at 80. The limit is that it is
        // there; a kernel that holds these would change the card and this.
        EXPECT_LT(std::fabs(low_by[0][0]), 0.05); // 40 dB under at 1e-3: followed
        EXPECT_GT(low_by[0][2], 0.3);             // 80 dB under at 1e-3: low
        EXPECT_GT(low_by[1][1], 0.3);             // 60 dB under at 1e-4: low
        EXPECT_GT(low_by[1][2], 20.0);            // 80 dB under at 1e-4: gone
        EXPECT_GT(low_by[0][3], 20.0);            // 100 dB under at 1e-3: gone
        EXPECT_GT(low_by[1][3], 20.0);            // 100 dB under at 1e-4: gone
        // The requirement's figures, each to its last digit.
        EXPECT_NEAR(low_by[0][0], 0.000, 0.0005);
        EXPECT_NEAR(low_by[0][1], 0.002, 0.0005);
        EXPECT_NEAR(low_by[0][2], 0.858, 0.0005);
        EXPECT_NEAR(low_by[1][0], 0.002, 0.0005);
        EXPECT_NEAR(low_by[1][1], 0.810, 0.0005);
#endif
    }

    /// The ramp's law, written out: what a stage of one channel does with a design that moves.
    template <typename S, std::size_t Sections>
    class reference_filter {
      public:
        using design_t = catenae::svf_design<S, Sections>;

        explicit reference_filter(const design_t& d)
        : m_goal(d.rows())
        , m_derived(d.derived()) {}

        /// A section's five words as the next frame would apply them with `remaining` left.
        std::array<S, 5> words(std::size_t s, std::uint32_t remaining) const {
            if (remaining == 0) {
                return m_goal[s];
            }
            std::array<S, 5> w{};
            for (std::size_t j = 0; j < 5; ++j) {
                w[j] = m_goal[s][j] - m_step[s][j] * static_cast<S>(remaining);
            }
            for (std::size_t j = 0; j < 2; ++j) {
                w[j] = w[j] < m_floor[s][j] ? m_floor[s][j] : w[j];
            }
            return w;
        }

        /// One frame at `d`, which may be a design other than the last frame's.
        S frame(const design_t& d, S v0) {
            if (!same_bytes(m_goal, d.rows())) {
                const std::uint32_t ramp = d.ramp_frames();
                if (ramp == 0) {
                    m_goal      = d.rows();
                    m_derived   = d.derived();
                    m_remaining = 0;
                }
                else {
                    for (std::size_t s = 0; s < Sections; ++s) {
                        const std::array<S, 5> now = words(s, m_remaining);
                        for (std::size_t j = 0; j < 5; ++j) {
                            m_step[s][j] = (d.rows()[s][j] - now[j]) / static_cast<S>(ramp);
                        }
                        for (std::size_t j = 0; j < 2; ++j) {
                            m_floor[s][j] = std::min(now[j], d.rows()[s][j]);
                        }
                    }
                    m_goal      = d.rows();
                    m_remaining = ramp;
                }
            }
            S v = v0;
            if (m_remaining > 0) {
                --m_remaining;
                for (std::size_t s = 0; s < Sections; ++s) {
                    const std::array<S, 5> w = words(s, m_remaining);
                    if (m_remaining == 0) {
                        m_derived[s] = d.derived()[s];
                    }
                    else {
                        const S a1   = S{1} / (S{1} + w[0] * (w[0] + w[1]));
                        m_derived[s] = {a1, w[0] * a1};
                    }
                    v = svf_reference::frame(w, m_derived[s][0], m_derived[s][1], m_ic[s], v);
                }
            }
            else {
                for (std::size_t s = 0; s < Sections; ++s) {
                    v = svf_reference::frame(m_goal[s], m_derived[s][0], m_derived[s][1], m_ic[s], v);
                }
            }
            return v;
        }

        std::uint32_t remaining() const {
            return m_remaining;
        }

      private:
        std::array<std::array<S, 5>, Sections> m_goal;
        std::array<std::array<S, 5>, Sections> m_step{};
        std::array<std::array<S, 2>, Sections> m_floor{};
        std::array<std::array<S, 2>, Sections> m_derived;
        std::array<std::array<S, 2>, Sections> m_ic{};
        std::uint32_t                          m_remaining = 0;
    };

    // A design set between calls is ramped to: each frame's words are the goal less the step
    // times the frames left, g and k not below their floor, and a1 and a2 are derived from them.
    //
    // @relation(CAT-SVF-007, scope=function)
    TYPED_TEST(svf_formats, ADesignSetBetweenCallsIsRampedTo) {
        using sample      = TypeParam;
        const auto start  = made<sample, 2>(spec<sample>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 0.2));
        const auto higher = made<sample, 2>(spec<sample>(svf_response::highpass, 0.2, 1.0, 0.0, 0.0, 0.9));
        for (const std::uint32_t ramp : {1U, 2U, 7U, 480U}) {
            const auto                  to = higher.with_ramp_frames(ramp);
            const std::vector<sample>   in = noise<sample>(700, 29);
            rig<sample, 1, 2>           mine(start);
            reference_filter<sample, 2> want(start);
            std::vector<sample>         out;
            std::vector<sample>         reference;
            mine.run(in, 0, 60, out);
            for (std::size_t n = 0; n < 60; ++n) {
                reference.push_back(want.frame(start, in[n]));
            }
            mine.stage.set_design(to);
            // The first frame of the ramp: the stage's own state holds the law's terms.
            mine.run(in, 60, 1, out);
            reference.push_back(want.frame(to, in[60]));
            EXPECT_EQ(mine.st.remaining, ramp - 1);
            EXPECT_TRUE(same_bytes(mine.st.goal, to.rows()));
            for (std::size_t s = 0; s < 2; ++s) {
                for (std::size_t j = 0; j < 5; ++j) {
                    EXPECT_EQ(mine.st.step[s][j], (to.rows()[s][j] - start.rows()[s][j]) / static_cast<sample>(ramp));
                }
                EXPECT_EQ(mine.st.memo[s].floor[0], std::min(start.rows()[s][0], to.rows()[s][0]));
                EXPECT_EQ(mine.st.memo[s].floor[1], std::min(start.rows()[s][1], to.rows()[s][1]));
            }
            mine.run(in, 61, in.size() - 61, out);
            for (std::size_t n = 61; n < in.size(); ++n) {
                reference.push_back(want.frame(to, in[n]));
            }
            EXPECT_TRUE(catenae_test::bit_equal(out, reference)) << "a ramp of " << ramp;
        }
        // A design set while a ramp runs is ramped to from the words the last frame applied,
        // down as well as up.
        const auto                  back = start.with_ramp_frames(300);
        const auto                  up   = higher.with_ramp_frames(200);
        const std::vector<sample>   in   = noise<sample>(900, 31);
        rig<sample, 1, 2>           mine(start);
        reference_filter<sample, 2> want(start);
        std::vector<sample>         out;
        std::vector<sample>         reference;
        const auto both = [&](const catenae::svf_design<sample, 2>& d, std::size_t from, std::size_t frames) {
            mine.stage.set_design(d);
            mine.run(in, from, frames, out);
            for (std::size_t n = from; n < from + frames; ++n) {
                reference.push_back(want.frame(d, in[n]));
            }
        };
        both(start, 0, 100);
        both(up, 100, 77);    // part of the way up
        both(back, 177, 400); // and back, landing
        both(up, 577, 323);
        EXPECT_TRUE(catenae_test::bit_equal(out, reference));
        EXPECT_EQ(mine.st.remaining, want.remaining());
        // A word part way is part of the way: a thousandth of 0.3 to 1.7 after one frame of 1000.
        using one_t                  = catenae::svf_design<sample, 1>;
        const catenae::svf_numbers n = {0.0f, 0.0f, 10, 10, 0.0f};
        const one_t                from_low =
            one_t::from_table({{{sample(0.3), sample(1.0), sample(0.0), sample(0.0), sample(1.0)}}}, n);
        const one_t to_high =
            one_t::from_table({{{sample(1.7), sample(1.0), sample(0.0), sample(0.0), sample(1.0)}}}, n, 1000);
        rig<sample, 1, 1>         slow(from_low);
        const std::vector<sample> one_frame(1, sample{0});
        static_cast<void>(slow.run(one_frame));
        slow.stage.set_design(to_high);
        static_cast<void>(slow.run(one_frame));
        const std::array<sample, 5> word =
            catenae::detail::svf_ramp_row(slow.st.goal[0], slow.st.step[0], slow.st.memo[0].floor, slow.st.remaining);
        EXPECT_NEAR(static_cast<double>(word[0]), 0.3 + 1.4 / 1000.0, 1e-6);
    }

    // The ramp's last frame and every frame after apply the new design exactly: from then on
    // the output is that of a stage whose state was copied at that frame and whose design never
    // moved.
    //
    // @relation(CAT-SVF-008, scope=function)
    TYPED_TEST(svf_formats, ARampLandsOnItsDesignExactly) {
        using sample                  = TypeParam;
        constexpr std::uint32_t ramp  = 96;
        const auto              start = made<sample, 4>(spec<sample>(svf_response::lowpass, 0.003, 1.0, 0.0, 0.0, 0.6));
        const auto              to = made<sample, 4>(spec<sample>(svf_response::notch, 0.11, 1.0, 0.0, 0.0, 0.1, ramp));
        const std::vector<sample> in = noise<sample>(2 * 1200, 37);
        rig<sample, 2, 4>         mine(start);
        std::vector<sample>       out;
        mine.run(in, 0, 200, out);
        mine.stage.set_design(to);
        mine.run(in, 200, ramp - 1, out);
        EXPECT_EQ(mine.st.remaining, 1U);
        // Before the last frame: a stage that never moved, with these states.
        rig<sample, 2, 4> fresh(to);
        fresh.st.ic = mine.st.ic;
        mine.run(in, 200 + ramp - 1, 1, out);
        EXPECT_EQ(mine.st.remaining, 0U);
        EXPECT_TRUE(same_bytes(mine.st.goal, to.rows())) << "the design's rows";
        EXPECT_TRUE(same_bytes(mine.st.derived, to.derived())) << "the design's a1 and a2, copied";
        std::vector<sample> landed;
        fresh.run(in, 200 + ramp - 1, 1, landed);
        EXPECT_TRUE(std::equal(landed.begin(), landed.end(), out.end() - 2)) << "the ramp's last frame";
        EXPECT_TRUE(same_bytes(fresh.st.ic, mine.st.ic));
        std::vector<sample> rest;
        std::vector<sample> want;
        mine.run(in, 200 + ramp, 1200 - 200 - ramp, rest);
        fresh.run(in, 200 + ramp, 1200 - 200 - ramp, want);
        EXPECT_TRUE(catenae_test::bit_equal(rest, want));
    }

    // A ramp of 0 frames jumps: the first frame is at the new design.
    //
    // @relation(CAT-SVF-009, scope=function)
    TYPED_TEST(svf_formats, ARampOfNoFramesJumps) {
        using sample                    = TypeParam;
        const auto                start = made<sample>(spec<sample>(svf_response::lowpass, 0.02, 4.0));
        const auto                to    = made<sample>(spec<sample>(svf_response::bandpass, 0.3, 0.5));
        const std::vector<sample> in    = noise<sample>(600, 41);
        rig<sample, 1, 1>         mine(start);
        std::vector<sample>       out;
        mine.run(in, 0, 250, out);
        rig<sample, 1, 1> fresh(to);
        fresh.st.ic = mine.st.ic;
        mine.stage.set_design(to);
        std::vector<sample> after;
        std::vector<sample> want;
        mine.run(in, 250, 1, after);
        EXPECT_EQ(mine.st.remaining, 0U);
        EXPECT_TRUE(same_bytes(mine.st.goal, to.rows()));
        EXPECT_TRUE(same_bytes(mine.st.derived, to.derived()));
        mine.run(in, 251, 349, after);
        fresh.run(in, 250, 350, want);
        EXPECT_TRUE(catenae_test::bit_equal(after, want));
    }

    // A state whose row holds a word that is not finite jumps: every frame of a ramp from it
    // would not be finite either.
    //
    // @relation(CAT-SVF-010, scope=function)
    TYPED_TEST(svf_formats, AStateThatIsNotFiniteJumps) {
        using sample     = TypeParam;
        const auto start = made<sample, 2>(spec<sample>(svf_response::lowpass, 0.02, 1.0, 0.0, 0.0, 0.0, 400));
        const auto to    = made<sample, 2>(spec<sample>(svf_response::lowpass, 0.2, 1.0, 0.0, 0.0, 0.0, 400));
        const std::vector<sample> in = noise<sample>(64, 43);
        for (const sample bad : {std::numeric_limits<sample>::quiet_NaN(), std::numeric_limits<sample>::infinity(),
                                 -std::numeric_limits<sample>::infinity()}) {
            for (const bool mid_ramp : {false, true}) {
                rig<sample, 1, 2>   mine(start);
                std::vector<sample> out;
                if (mid_ramp) {
                    mine.stage.set_design(to);
                    mine.run(in, 0, 8, out);
                    mine.st.step[1][3] = bad; // a step that is not finite: the word now is not either
                    mine.stage.set_design(start);
                }
                else {
                    mine.st.goal[0][0] = bad;
                    mine.stage.set_design(to);
                }
                const catenae::svf_design<sample, 2>& goal = mine.stage.design();
                mine.run(in, 8, 1, out);
                EXPECT_EQ(mine.st.remaining, 0U);
                EXPECT_TRUE(same_bytes(mine.st.goal, goal.rows()));
                EXPECT_TRUE(same_bytes(mine.st.derived, goal.derived()));
                mine.run(in, 9, 40, out);
                for (const sample v : out) {
                    EXPECT_TRUE(catenae::detail::svf_finite(v));
                }
            }
        }
    }

    // A ramp starts in the first call of at least one frame after the design changed. A call of
    // no frames changes nothing, so a design set and replaced before any frame ran is never
    // ramped from; and a design that differs only in its ramp starts nothing.
    //
    // @relation(CAT-SVF-011, scope=function)
    TYPED_TEST(svf_formats, ARampStartsInTheFirstCallWithAFrame) {
        using sample                 = TypeParam;
        const auto                a  = made<sample>(spec<sample>(svf_response::lowpass, 0.02, 2.0));
        const auto                b  = made<sample>(spec<sample>(svf_response::lowpass, 0.3, 0.6, 0.0, 0.0, 0.0, 50));
        const auto                c  = made<sample>(spec<sample>(svf_response::highpass, 0.1, 1.0, 0.0, 0.0, 0.0, 200));
        const std::vector<sample> in = noise<sample>(400, 47);
        rig<sample, 1, 1>         mine(a);
        std::vector<sample>       out;
        mine.run(in, 0, 30, out);
        const auto before = mine.st;
        mine.stage.set_design(b);
        mine.run(in, 30, 0, out); // no frames: nothing starts
        EXPECT_TRUE(same_bytes(mine.st, before));
        EXPECT_EQ(mine.stage.latency().nominal, b.latency().nominal) << "it reports the design it is going to";
        EXPECT_EQ(mine.stage.tail_frames(), b.tail_frames());
        mine.stage.set_design(c);
        mine.run(in, 30, 1, out);
        EXPECT_EQ(mine.st.remaining, 199U);
        for (std::size_t j = 0; j < 5; ++j) { // from a, which a frame applied, and not from b
            EXPECT_EQ(mine.st.step[0][j], (c.rows()[0][j] - a.rows()[0][j]) / sample{200});
        }
        // The same rows with another ramp: nothing of the ramp in progress changes.
        mine.run(in, 31, 9, out);
        const auto during = mine.st;
        mine.stage.set_design(c.with_ramp_frames(5));
        mine.run(in, 40, 1, out);
        EXPECT_EQ(mine.st.remaining, during.remaining - 1);
        EXPECT_TRUE(same_bytes(mine.st.step, during.step));
        // And at rest it starts none.
        rig<sample, 1, 1> still(a);
        still.stage.set_design(a.with_ramp_frames(7));
        std::vector<sample> quiet;
        still.run(in, 0, 5, quiet);
        EXPECT_EQ(still.st.remaining, 0U);
        rig<sample, 1, 1>   plain(a);
        std::vector<sample> want;
        plain.run(in, 0, 5, want);
        EXPECT_TRUE(catenae_test::bit_equal(quiet, want));
    }

    // A ramping stage gives the same bits under any split of its frames into calls, a split
    // inside the ramp and a design set mid-ramp included.
    //
    // @relation(CAT-SVF-012, scope=function)
    TYPED_TEST(svf_formats, ARampIsTheSameInAnySplit) {
        using sample                     = TypeParam;
        constexpr std::size_t     frames = 700;
        const auto                a = made<sample, 2>(spec<sample>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 0.3));
        const auto                b = made<sample, 2>(spec<sample>(svf_response::peak, 0.2, 1.0, 0.0, 0.0, 0.8, 200));
        const auto                c = made<sample, 2>(spec<sample>(svf_response::morph, 0.05, 1.0, 0.0, 0.4, 0.5, 300));
        const std::vector<sample> in = noise<sample>(frames * 2, 53);
        // The design is set before frame 50 and again before frame 120, which is inside the first ramp.
        const std::array<std::size_t, 4> marks    = {0, 50, 120, frames};
        const auto                       run_with = [&](std::uint32_t seed) -> std::vector<sample> {
            rig<sample, 2, 2>   mine(a);
            std::vector<sample> out;
            for (std::size_t part = 0; part + 1 < marks.size(); ++part) {
                if (part == 1) {
                    mine.stage.set_design(b);
                }
                if (part == 2) {
                    mine.stage.set_design(c);
                }
                const std::size_t from  = marks[part];
                const std::size_t count = marks[part + 1] - from;
                if (seed == 0) {
                    mine.run(in, from, count, out);
                    continue;
                }
                std::size_t at = from;
                for (const std::size_t n : catenae_test::splits(count, 1 + seed * 5, seed)) {
                    mine.run(in, at, n, out);
                    at += n;
                }
            }
            return out;
        };
        const std::vector<sample> whole = run_with(0);
        for (std::uint32_t seed = 1; seed < 8; ++seed) {
            EXPECT_TRUE(catenae_test::bit_equal(whole, run_with(seed))) << "split pattern " << seed;
        }
    }

    // With no input no sequence of designs makes a filter louder: the sum of the squares of a
    // section's two states does not grow, whatever each frame's design is, past what rounding
    // the words adds.
    //
    // @relation(CAT-SVF-013, scope=function)
    TYPED_TEST(svf_formats, WithNoInputNoDesignAddsToTheStates) {
        using sample = TypeParam;
#if defined(CATENAE_TEST_EMULATED)
        constexpr int starts = 4;
        constexpr int frames = 100;
#else
        constexpr int starts = 100;
        constexpr int frames = 400;
#endif
        const auto                low  = static_cast<double>(catenae::svf_min_frequency<sample>);
        const auto                high = static_cast<double>(catenae::svf_max_frequency<sample>);
        catenae_test::signal      random(59);
        const auto                uniform = [&] { return 0.5 + 0.5 * static_cast<double>(random.next<float>()); };
        double                    worst   = -1.0;
        const std::vector<sample> zero(1, sample{0});
        for (int i = 0; i < starts; ++i) {
            rig<sample, 1, 1> mine(made<sample>(spec<sample>(svf_response::lowpass, 0.1)));
            mine.st.ic[0][0] = {static_cast<sample>(2.0 * uniform() - 1.0), static_cast<sample>(2.0 * uniform() - 1.0)};
            for (int n = 0; n < frames; ++n) {
                // A corner anywhere in the range, from either end, and a Q anywhere in its own.
                const double t = uniform();
                const double f = uniform() < 0.5 ? low * std::pow(0.25 / low, t)
                                                 : 0.5 - (0.5 - high) * std::pow(0.25 / (0.5 - high), t);
                const double q = 0.0625 * std::pow(1600.0, uniform());
                mine.stage.set_design(made<sample>(spec<sample>(svf_response::lowpass, f, q)));
                const double before =
                    static_cast<double>(mine.st.ic[0][0][0]) * static_cast<double>(mine.st.ic[0][0][0])
                    + static_cast<double>(mine.st.ic[0][0][1]) * static_cast<double>(mine.st.ic[0][0][1]);
                static_cast<void>(mine.run(zero));
                const double after =
                    static_cast<double>(mine.st.ic[0][0][0]) * static_cast<double>(mine.st.ic[0][0][0])
                    + static_cast<double>(mine.st.ic[0][0][1]) * static_cast<double>(mine.st.ic[0][0][1]);
                if (before > 1e-20) {
                    worst = std::max(worst, (after - before) / before);
                }
            }
        }
        std::printf("%s: zero input and a new design every frame, %d frames: ic1^2 + ic2^2 grows by at most %.1e of "
                    "itself\n",
                    is_double<sample> ? "double" : "float", starts * frames, worst);
        // The requirement's words: in double not at all (-1.3e-13 on the hosted Linux leg, below
        // zero), in float at most 1.9e-7 of itself to its last digit, a rounding of the states'
        // own arithmetic.
        EXPECT_LE(worst, is_double<sample> ? 0.0 : 1.95e-7);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figure in float, over its 40,000 frames, to its last digit.
        if (!is_double<sample>) {
            EXPECT_NEAR(worst, 1.9e-7, 0.05e-7);
        }
#endif
    }

    /// The largest step between two frames of output after frame `from`.
    template <typename S>
    double largest_step(const std::vector<S>& y, std::size_t from) {
        double top = 0.0;
        for (std::size_t n = from + 1; n < y.size(); ++n) {
            top = std::max(top, std::fabs(static_cast<double>(y[n]) - static_cast<double>(y[n - 1])));
        }
        return top;
    }

    // A redesign has a transient, which the ramp spreads: a limit, measured beside biquad's for
    // the same pair of designs, which steps.
    //
    // @relation(CAT-SVF-014, scope=function)
    TEST(svf, ARedesignsTransientIsMeasured) {
        constexpr std::size_t change = 4000;
        constexpr std::size_t frames = 12000;
        constexpr double      from_f = 0.005;
        constexpr double      to_f   = 0.02;
        // A DC and a tone in the passband: the output's own largest step is small.
        std::vector<float> in(frames);
        for (std::size_t n = 0; n < frames; ++n) {
            in[n] = static_cast<float>(0.4 + 0.4 * std::sin(2.0 * pi * 0.001 * static_cast<double>(n)));
        }
        const auto period = static_cast<std::uint32_t>(1.0 / to_f);
        std::printf("a low-pass of Q 4 moved from %.3g to %.3g of the rate under a DC and a tone: the largest step "
                    "between two frames of output, before and after\n",
                    from_f, to_f);
        std::array<double, 3> after{};
        double                before = 0.0;
        for (std::size_t i = 0; i < 3; ++i) {
            const std::uint32_t ramp = i == 0 ? std::uint32_t{0} : (i == 1 ? period : 10 * period);
            rig<float, 1, 1>    mine(made<float>(spec<float>(svf_response::lowpass, from_f, 4.0)));
            std::vector<float>  out;
            mine.run(in, 0, change, out);
            before = largest_step(out, change / 2);
            mine.stage.set_design(made<float>(spec<float>(svf_response::lowpass, to_f, 4.0, 0.0, 0.0, 0.0, ramp)));
            mine.run(in, change, frames - change, out);
            after[i] = largest_step(out, change - 1);
            std::printf("  svf, a ramp of %4u frames: %.6f before, %.6f after\n", static_cast<unsigned>(ramp), before,
                        after[i]);
        }
        const auto a = catenae::biquad_design<float>::from_spec({catenae::biquad_response::lowpass, from_f, 4.0, 0.0});
        const auto b = catenae::biquad_design<float>::from_spec({catenae::biquad_response::lowpass, to_f, 4.0, 0.0});
        ASSERT_TRUE(a.has_value() && b.has_value());
        catenae::biquad<float, 1, 1>        other(*a);
        catenae::biquad<float, 1, 1>::state st{};
        catenae::no_workspace               ws{};
        std::vector<float>                  out(frames);
        static_cast<void>(
            other.run(st, ws, catenae::span<const float>(in.data(), change), catenae::span<float>(out.data(), change)));
        other.set_design(*b);
        static_cast<void>(other.run(st, ws, catenae::span<const float>(in.data() + change, frames - change),
                                    catenae::span<float>(out.data() + change, frames - change)));
        const double direct = largest_step(out, change - 1);
        std::printf("  biquad, its step:           %.6f after\n", direct);
        // Measured on the hosted Linux leg: the card's requirement quotes these lines. The
        // band-pass node's state is the output's slope over g, so a jump to a corner four times
        // higher makes the slope four times steeper until the filter has settled again: 0.0104
        // against 0.0026 before, where a direct form's step is 0.0090. A ramp of one period of
        // the new corner halves it and a ramp of ten leaves 0.0030.
        EXPECT_LT(after[1], after[0]);
        EXPECT_LT(after[2], after[1]);
        EXPECT_LE(after[2], 1.5 * before);
        EXPECT_GT(after[0], 2.0 * before); // the limit: a jump has a transient
        EXPECT_GT(direct, after[1]);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figures, each to its last digit.
        EXPECT_NEAR(before, 0.0026, 0.00005);
        EXPECT_NEAR(after[0], 0.0104, 0.00005);
        EXPECT_NEAR(after[1], 0.0050, 0.00005);
        EXPECT_NEAR(after[2], 0.0030, 0.00005);
        EXPECT_NEAR(direct, 0.0090, 0.00005);
#endif
    }

    /// The sum of the magnitudes of each state's impulse response: the largest a state of a
    /// steady design can reach for an input within 1.
    double steady_reach(const catenae::svf_design<double, 1>& d) {
        rig<double, 1, 1>   mine(d);
        std::vector<double> x(1, 1.0);
        double              s1 = 0.0;
        double              s2 = 0.0;
#if defined(CATENAE_TEST_EMULATED)
        constexpr std::size_t longest = 40000;
#else
        constexpr std::size_t longest = 4000000;
#endif
        for (std::size_t n = 0; n < longest; ++n) {
            static_cast<void>(mine.run(x));
            x[0] = 0.0;
            s1 += std::fabs(mine.st.ic[0][0][0]);
            s2 += std::fabs(mine.st.ic[0][0][1]);
            if (n > 64 && std::fabs(mine.st.ic[0][0][0]) + std::fabs(mine.st.ic[0][0][1]) < 1e-13 * (s1 + s2)) {
                break;
            }
        }
        return std::max(s1, s2);
    }

    // What moving the design does to the states with an input is measured and not bounded: a
    // limit. Among four extreme designs, each change a jump, the hardest sequence this can make
    // does not pass the hardest of the four alone on its own worst input.
    //
    // @relation(CAT-SVF-015, scope=function)
    TEST(svf, TheStatesUnderTheHardestSequencesAreMeasured) {
#if defined(CATENAE_TEST_EMULATED)
        constexpr std::size_t frames = 1500;
#else
        constexpr std::size_t frames = 20000;
#endif
        const std::array<catenae::svf_design<double, 1>, 4> four = {
            made<double>(spec<double>(svf_response::lowpass, 0.0005, 20.0)),
            made<double>(spec<double>(svf_response::lowpass, 0.49, 20.0)),
            made<double>(spec<double>(svf_response::bandpass, 0.2, 50.0)),
            made<double>(spec<double>(svf_response::lowpass, 0.02, 0.5))};
        // Noise within 1, a design in turn every 7 frames.
        const std::vector<double> x = noise<double>(frames, 61, 1.0);
        rig<double, 1, 1>         turned(four[0]);
        double                    on_noise = 0.0;
        for (std::size_t n = 0; n < frames; ++n) {
            turned.stage.set_design(four[(n / 7) % 4]);
            std::vector<double> out;
            turned.run(x, n, 1, out);
            on_noise = std::max({on_noise, std::fabs(turned.st.ic[0][0][0]), std::fabs(turned.st.ic[0][0][1])});
        }
        // The input's sign and the design both chosen each frame to raise the states most.
        rig<double, 1, 1> driven(four[0]);
        double            greedy = 0.0;
        for (std::size_t n = 0; n < frames; ++n) {
            double                                  best = -1.0;
            catenae::svf<double, 1, 1>::state       kept = driven.st;
            const catenae::svf<double, 1, 1>::state from = driven.st;
            for (const auto& d : four) {
                for (const double sign : {-1.0, 1.0}) {
                    rig<double, 1, 1> trial(d);
                    trial.st.ic = from.ic;
                    static_cast<void>(trial.run(std::vector<double>(1, sign)));
                    const double e =
                        trial.st.ic[0][0][0] * trial.st.ic[0][0][0] + trial.st.ic[0][0][1] * trial.st.ic[0][0][1];
                    if (e > best) {
                        best = e;
                        kept = trial.st;
                    }
                }
            }
            driven.st.ic = kept.ic;
            greedy       = std::max({greedy, std::fabs(driven.st.ic[0][0][0]), std::fabs(driven.st.ic[0][0][1])});
        }
        double steady = 0.0;
        for (const auto& d : four) {
            steady = std::max(steady, steady_reach(d));
        }
        std::printf(
            "four extreme designs, a jump at each change, an input within 1, %u frames: on noise with a "
            "design in turn every 7 frames the largest state is %.1f; with the input and the design chosen each "
            "frame to raise the states, %.1f; the largest any of the four reaches alone on its own worst input, "
            "%.1f\n",
            static_cast<unsigned>(frames), on_noise, greedy, steady);
        EXPECT_LT(on_noise, greedy);
        EXPECT_LT(greedy, steady);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figures, each to its last digit: 15.6 on noise, 643.8 driven, 810.9
        // alone.
        EXPECT_NEAR(on_noise, 15.6, 0.05);
        EXPECT_NEAR(greedy, 643.8, 0.05);
        EXPECT_NEAR(steady, 810.9, 0.05);
#endif
    }

    /// After a full-scale square wave and then the tail's frames of zero input, the largest
    /// output over 256 frames more, as a multiple of the residue.
    template <typename S, std::size_t Sections>
    double after_its_tail(const catenae::svf_design<S, Sections>& d) {
        rig<S, 1, Sections> mine(d);
        std::vector<S>      in(4096);
        for (std::size_t n = 0; n < in.size(); ++n) {
            in[n] = (n / 32) % 2 == 0 ? S{1} : S{-1};
        }
        static_cast<void>(mine.run(in));
        // The tail in buffers: a double's is up to 236,094 frames here, more than a bare-metal
        // image's heap holds at once, and the stage is the same in any split into calls.
        const std::vector<S> zeros(4096, S{0});
        std::size_t          left = d.tail_frames();
        for (; left >= zeros.size(); left -= zeros.size()) {
            static_cast<void>(mine.run(zeros));
        }
        if (left > 0) {
            static_cast<void>(mine.run(std::vector<S>(left, S{0})));
        }
        const std::vector<S> after   = mine.run(std::vector<S>(256, S{0}));
        const double         residue = svf_reference::residue_of(d.flush_residue());
        double               top     = 0.0;
        for (const S v : after) {
            top = std::max(top, std::fabs(static_cast<double>(v)) / residue);
        }
        return top;
    }

    // After its exact tail of zero input a steady stage's output is within its residue, with
    // the thread's flush-to-zero on and with it off. At audit the stage checks the build's
    // setting, so it runs under the other one in the boundary build only.
    //
    // @relation(CAT-SVF-016, scope=function)
    TYPED_TEST(svf_formats, AfterItsTailTheOutputIsWithinTheResidue) {
        using sample = TypeParam;
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<double> corners = {0.05, 0.45};
#else
        const std::vector<double> corners = {0.005, 0.05, 0.25, 0.45};
#endif
        for (const bool on : {true, false}) {
            if (catenae::detail::k_audit_level
                && catenae::detail::k_subnormal_control<sample> && on != (CATENAE_FLUSH_TO_ZERO != 0)) {
                continue;
            }
            const catenae_test::flush_to_zero_scope scope(on);
            for (const double f : corners) {
                EXPECT_LE(after_its_tail(made<sample>(spec<sample>(svf_response::lowpass, f))), 1.0) << f;
                EXPECT_LE(after_its_tail(made<sample>(spec<sample>(svf_response::bandpass, f, 8.0))), 1.0) << f;
                EXPECT_LE(after_its_tail(made<sample>(spec<sample>(svf_response::bell, f, 3.0, 9.0))), 1.0) << f;
                EXPECT_LE(after_its_tail(made<sample>(spec<sample>(svf_response::high_shelf, f, butter, -6.0))), 1.0)
                    << f;
                EXPECT_LE(after_its_tail(made<sample, 2>(spec<sample>(svf_response::highpass, f, 1.0, 0.0, 0.0, 0.5))),
                          1.0)
                    << f;
                EXPECT_LE(after_its_tail(made<sample, 4>(spec<sample>(svf_response::lowpass, f, 1.0, 0.0, 0.0, 0.9))),
                          1.0)
                    << f;
            }
        }
    }

    // A stage flushed while it ramps can take longer than the tail it reports, which is the
    // design's it is going to: a limit. The ramp's frames more are enough.
    //
    // @relation(CAT-SVF-017, scope=function)
    TEST(svf, AStageFlushedMidRampNeedsItsRampsFramesMore) {
        constexpr std::uint32_t ramp = 6000;
        const auto              slow = made<float>(spec<float>(svf_response::lowpass, 0.001, 10.0));
        const auto              fast = made<float>(spec<float>(svf_response::lowpass, 0.25, 0.5, 0.0, 0.0, 0.0, ramp));
        ASSERT_LT(fast.tail_frames(), 64U);
        const auto driven = [&] {
            rig<float, 1, 1>   mine(slow);
            std::vector<float> in(4096);
            for (std::size_t n = 0; n < in.size(); ++n) {
                in[n] = (n / 256) % 2 == 0 ? 1.0f : -1.0f;
            }
            static_cast<void>(mine.run(in));
            mine.stage.set_design(fast);
            return mine;
        };
        const double residue = svf_reference::residue_of(fast.flush_residue());
        // The reported tail alone: the stage is still most of the way from the slow design.
        rig<float, 1, 1> early = driven();
        EXPECT_EQ(early.stage.tail_frames(), fast.tail_frames());
        static_cast<void>(early.run(std::vector<float>(fast.tail_frames(), 0.0f)));
        const std::vector<float> still = early.run(std::vector<float>(16, 0.0f));
        EXPECT_GT(std::fabs(static_cast<double>(still[0])), 1e6 * residue);
        // The ramp's frames and the tail: at rest.
        rig<float, 1, 1> late = driven();
        static_cast<void>(late.run(std::vector<float>(ramp + fast.tail_frames(), 0.0f)));
        for (const float v : late.run(std::vector<float>(256, 0.0f))) {
            EXPECT_LE(std::fabs(static_cast<double>(v)), residue);
        }
    }

    // A non-finite input stays in the states until reset().
    //
    // @relation(CAT-SVF-018, scope=function)
    TYPED_TEST(svf_formats, ANonFiniteInputStaysUntilReset) {
        using sample = TypeParam;
        for (const sample bad : {std::numeric_limits<sample>::quiet_NaN(), std::numeric_limits<sample>::infinity()}) {
            rig<sample, 1, 2>   mine(made<sample, 2>(spec<sample>(svf_response::lowpass, 0.1)));
            std::vector<sample> in(200, sample(0.25));
            in[20]                        = bad;
            const std::vector<sample> out = mine.run(in);
            EXPECT_TRUE(catenae::detail::svf_finite(out[19]));
            for (std::size_t n = 24; n < out.size(); ++n) {
                ASSERT_FALSE(catenae::detail::svf_finite(out[n])) << n;
            }
            mine.stage.reset(mine.st);
            for (const sample v : mine.run(std::vector<sample>(200, sample(0.25)))) {
                ASSERT_TRUE(catenae::detail::svf_finite(v));
            }
        }
    }

    // At audit a call checks that the thread flushes subnormals as the build states.
    //
    // @relation(CAT-SVF-019, scope=function)
    TEST(svf, AtAuditRunChecksTheFlushToZeroSetting) {
        const catenae::svf<float, 1>  stage(made<float>(spec<float>(svf_response::lowpass, 0.1)));
        catenae::svf<float, 1>::state st{};
        catenae::no_workspace         ws{};
        std::array<float, 8>          buffer{};
        stage.reset(st);
        const auto run = [&] {
            static_cast<void>(stage.run(st, ws, catenae::span<const float>(buffer), catenae::span<float>(buffer)));
        };
        run(); // the battery's setting is the build's
        if constexpr (catenae::detail::k_subnormal_control<float>) {
            const catenae_test::flush_to_zero_scope other(CATENAE_FLUSH_TO_ZERO == 0);
            if constexpr (catenae::detail::k_audit_level) {
                CATENAE_EXPECT_CHECK(catenae::check::flush_to_zero, run());
            }
            else {
                run(); // at boundary nothing is read
            }
        }
        EXPECT_TRUE(catenae::detail::flush_to_zero_as_stated<float>());
    }

    // It is configured by a design: `design_type`, `design()`, `set_design()`, and a static
    // from_spec() that is the designer's.
    //
    // @relation(CAT-SVF-020, scope=function)
    TYPED_TEST(svf_formats, ItIsConfiguredByItsDesign) {
        using sample  = TypeParam;
        using stage_t = catenae::svf<sample, 2, 2>;
        static_assert(std::is_same<typename stage_t::design_type, catenae::svf_design<sample, 2>>::value, "its design");
        static_assert(
            std::is_same<typename catenae::svf<sample, 1>::design_type, catenae::svf_design<sample, 1>>::value,
            "one section unless told");
        const catenae::svf_spec<sample> good       = spec<sample>(svf_response::notch, 0.07, 1.0, 0.0, 0.0, 0.4, 240);
        const auto                      made_stage = stage_t::from_spec(good);
        const auto                      design     = catenae::svf_design<sample, 2>::from_spec(good);
        ASSERT_TRUE(made_stage.has_value() && design.has_value());
        EXPECT_TRUE(same_bytes(made_stage->design().rows(), design->rows()));
        EXPECT_EQ(made_stage->design().ramp_frames(), 240U);
        const auto refused = stage_t::from_spec(good.with_resonance(sample(2)));
        ASSERT_FALSE(refused.has_value());
        EXPECT_EQ(refused.error(), status::out_of_range);
        const auto unsupported = stage_t::from_spec(good.with_response(svf_response::bell));
        ASSERT_FALSE(unsupported.has_value());
        EXPECT_EQ(unsupported.error(), status::unsupported);
        // A parameter changes as a design set: in a chain too, found by its type.
        auto       strip = catenae::chain(*made_stage) | catenae::gain<sample, 2>{sample(0.5), 0};
        const auto other = catenae::svf_design<sample, 2>::from_spec(good.with_frequency(sample(0.2)));
        ASSERT_TRUE(other.has_value());
        catenae::apply_design<stage_t>(strip, *other);
        EXPECT_TRUE(same_bytes(catenae::stage<stage_t>(strip).design().rows(), other->rows()));
        constexpr catenae::svf<sample, 1> constant(catenae::svf_design<sample, 1>::from_table(
            {{{sample(0.5), sample(1.0), sample(0.0), sample(0.0), sample(1.0)}}}, {1.0f, 0.5f, 100, 20, 1e-30f}));
        static_assert(constant.design().tail_frames() == 100, "a stage is a constant");
    }

    // In fixed point the stage has the contract's shape: two 64-bit states a section a channel
    // and a row of int32, and from_spec() makes it.
    //
    // @relation(CAT-SVF-021, scope=function)
    TEST(svf, InFixedPointItHasItsShape) {
        using fixed = catenae::svf<catenae::q31, 2, 4>;
        static_assert(catenae::stage_traits<fixed>::opted_in, "a stage");
        static_assert(catenae::stage_traits<catenae::svf<catenae::q15, 1>>::opted_in, "in q15");
        static_assert(catenae::stage_traits<catenae::svf<catenae::q4_27, 2, 2>>::opted_in, "in Q4.27");
        static_assert(std::is_same<fixed::input_port, catenae::port<catenae::q31, 2>>::value, "its port");
        static_assert(
            std::is_same<decltype(fixed::state::ic), std::array<std::array<std::array<std::int64_t, 2>, 4>, 2>>::value,
            "two 64-bit states a section a channel");
        static_assert(std::is_same<decltype(fixed::state::goal), std::array<std::array<std::int32_t, 5>, 4>>::value,
                      "a row of int32");
        static_assert(std::is_trivially_copyable<fixed::state>::value, "plain storage");
        EXPECT_TRUE(fixed::from_spec(spec<catenae::q31>(svf_response::lowpass, 0.1)).has_value());
        EXPECT_TRUE(
            (catenae::svf<catenae::q15, 1>::from_spec(spec<catenae::q15>(svf_response::highpass, 0.1)).has_value()));
    }

} // namespace
