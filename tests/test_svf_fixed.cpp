/// @file test_svf_fixed.cpp
/// @brief svf in q15, q31 and Q4.27 (include/catenae/svf.h, svf_design.h): what its states reach,
/// where they rest and what make() accepts, each measured and printed.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/svf.h"
#include "catenae/svf_design.h"
#include "catenae_test/harness.h"
#include "svf_reference.h"

namespace {

    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using catenae::svf_response;
    using svf_reference::spec;

    template <typename T>
    class svf_fixed_formats : public ::testing::Test {};

    using formats = ::testing::Types<q15, q31, q4_27>;
    TYPED_TEST_SUITE(svf_fixed_formats, formats, );

    /// A state's full scale, 2^55, and its limit, 180 of them.
    constexpr double full_scale  = 36028797018963968.0;
    constexpr double state_limit = 180.0 * full_scale;

    template <typename S>
    using raw_t = catenae::storage_t<S>;

    template <typename S>
    constexpr raw_t<S> most = std::numeric_limits<raw_t<S>>::max();

    template <typename S>
    constexpr raw_t<S> least = std::numeric_limits<raw_t<S>>::min();

    template <typename S>
    const char* format_name() {
        if constexpr (std::is_same<S, q15>::value) {
            return "q15";
        }
        else if constexpr (std::is_same<S, q31>::value) {
            return "q31";
        }
        else {
            return "Q4.27";
        }
    }

    /// A stage with its state, driven a frame at a time or a block at a time.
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

        void run(const std::vector<raw_t<S>>& in, std::vector<raw_t<S>>& out) {
            out.resize(in.size());
            const std::size_t wrote =
                stage.run(st, ws, catenae::span<const raw_t<S>>(in), catenae::span<raw_t<S>>(out));
            EXPECT_EQ(wrote, in.size() / Ch);
        }

        /// The largest of the channel's states, in full scales.
        double largest_state(std::size_t ch) const {
            double m = 0.0;
            for (const auto& section : st.ic[ch]) {
                for (const std::int64_t v : section) {
                    m = std::max(m, std::fabs(static_cast<double>(v)) / full_scale);
                }
            }
            return m;
        }
    };

    /// The frames in which a section of words decays from the states' limit to below their last
    /// bit, a quarter more, from the radius of its poles: `r^2 = (1 - g k + g^2) / (1 + g k + g^2)`
    /// for k up to 2. The kernel's own tail is shorter; this is what a test waits.
    inline std::size_t frames_to_rest(double g, double k) {
        const double r2    = (1.0 - g * k + g * g) / (1.0 + g * k + g * g);
        const double decay = -0.5 * std::log(r2);
        return static_cast<std::size_t>(1.25 * std::log(state_limit) / decay) + 1000;
    }

    /// A section's row of a response at a corner and Q, rounded to the words.
    inline std::array<std::int32_t, 5> words_of(svf_response r, double f, double q) {
        const svf_reference::row    row = svf_reference::row_of(r, f, q);
        std::array<std::int32_t, 5> w{};
        const double                v[5] = {row.g, row.k, row.m0, row.m1, row.m2};
        for (std::size_t j = 0; j < 5; ++j) {
            w[j] = static_cast<std::int32_t>(std::llround(v[j] * 67108864.0));
        }
        return w;
    }

    // --- Steps -------------------------------------------------------------------------------

    /// Whether every channel's output, after the design's tail with each channel's step held,
    /// is that channel's input for 256 frames more.
    template <typename S, std::size_t Sections>
    bool settles(const catenae::svf_design<S, Sections>& d, const std::array<raw_t<S>, 8>& levels) {
        rig<S, 8, Sections>   one(d);
        const std::size_t     hold  = d.tail_frames() + 256;
        const std::size_t     block = 4096;
        std::vector<raw_t<S>> in(block * 8);
        std::vector<raw_t<S>> out;
        for (std::size_t n = 0; n < block; ++n) {
            for (std::size_t c = 0; c < 8; ++c) {
                in[n * 8 + c] = levels[c];
            }
        }
        bool        held    = true;
        std::size_t settled = 0; // frames at the end every channel has been its level
        for (std::size_t at = 0; at < hold; at += block) {
            one.run(in, out);
            for (std::size_t n = 0; n < block; ++n) {
                bool all = true;
                for (std::size_t c = 0; c < 8; ++c) {
                    all = all && out[n * 8 + c] == levels[c];
                }
                settled = all ? settled + 1 : 0;
            }
        }
        held = settled >= 256 && settled + d.tail_frames() >= hold;
        return held;
    }

    // A low-pass settles from a step on the input's own value, whatever its level, in each
    // format: steps of full scale either way, of the last bit either way, of 327 and -7345 and of
    // two random levels, held for the design's tail. It prints the corners and Qs it ran and how
    // many settled, which is the lowest frequency each format holds by its steps.
    //
    // @relation(CAT-SVF-024, scope=function)
    TYPED_TEST(svf_fixed_formats, AStepSettlesOnItsInputExactly) {
        using sample = TypeParam;
        catenae_test::signal               noise(0x5f3759dfu);
        const std::array<raw_t<sample>, 8> levels = {most<sample>,
                                                     least<sample>,
                                                     raw_t<sample>{1},
                                                     raw_t<sample>{-1},
                                                     raw_t<sample>{327},
                                                     raw_t<sample>{-7345},
                                                     noise.next<raw_t<sample>>(),
                                                     noise.next<raw_t<sample>>()};
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<double> corners = {1e-2, 0.1}; // 1e-4 is a million frames a design
        const std::vector<double> qs      = {0.7071, 4.0};
#else
        const std::vector<double> corners = {1e-4, 1e-3, 1e-2, 0.1, 0.3, 0.45};
        const std::vector<double> qs      = {0.5, 0.7071, 1.0, 4.0, 20.0};
#endif
        std::printf("%s: low-passes settled on 8 steps each (one section by Q; four, the Butterworth of order 8):\n",
                    format_name<sample>());
        std::printf("  corner   ");
        for (const double q : qs) {
            std::printf("  Q %-6g", q);
        }
        std::printf("  four\n");
        for (const double f : corners) {
            std::printf("  %-8g ", f);
            for (const double q : qs) {
                const auto d = catenae::svf_design<sample, 1>::make(spec<sample>(svf_response::lowpass, f, q));
                ASSERT_TRUE(d.has_value()) << f << ", Q " << q;
                const bool ok = settles(*d, levels);
                std::printf("  %-8s", ok ? "yes" : "NO");
                EXPECT_TRUE(ok) << format_name<sample>() << " at " << f << ", Q " << q;
            }
            const auto d = catenae::svf_design<sample, 4>::make(spec<sample>(svf_response::lowpass, f));
            ASSERT_TRUE(d.has_value()) << f << ", four sections";
            const bool ok = settles(*d, levels);
            std::printf("  %s\n", ok ? "yes" : "NO");
            EXPECT_TRUE(ok) << format_name<sample>() << " at " << f << ", four sections";
        }
    }

    // --- Saturation and rest -----------------------------------------------------------------

    /// Six channels of one section's words, from rest: full-scale noise, a full-scale square at
    /// the corner and four random states within the limit; then zero input for `limit` frames and
    /// 2,048 more. Returns the frames after which every output was 0, and the largest state the
    /// drive reached, in full scales.
    template <typename S>
    std::pair<std::size_t, double> back_to_rest(const catenae::svf_design<S, 1>& d, double f, std::size_t drive,
                                                std::size_t limit, std::uint32_t seed) {
        rig<S, 6, 1>          one(d);
        catenae_test::signal  noise(seed);
        const std::size_t     block = 1024;
        std::vector<raw_t<S>> in(block * 6);
        std::vector<raw_t<S>> out;
        const double          period  = 1.0 / f;
        double                reached = 0.0;
        for (std::size_t at = 0; at < drive; at += block) {
            for (std::size_t n = 0; n < block; ++n) {
                const double phase = std::fmod(static_cast<double>(at + n), period) / period;
                in[n * 6 + 0]      = noise.next<raw_t<S>>();
                in[n * 6 + 1]      = phase < 0.5 ? most<S> : least<S>;
                for (std::size_t c = 2; c < 6; ++c) {
                    in[n * 6 + c] = 0;
                }
            }
            one.run(in, out);
            reached = std::max({reached, one.largest_state(0), one.largest_state(1)});
        }
        for (std::size_t c = 2; c < 6; ++c) {
            for (auto& v : one.st.ic[c][0]) {
                const double u = static_cast<double>(noise.next<std::int32_t>()) / 2147483648.0;
                v              = static_cast<std::int64_t>(u * state_limit);
            }
        }
        std::fill(in.begin(), in.end(), raw_t<S>{0});
        std::size_t quiet_from = 0; // the first frame from which every output is 0
        for (std::size_t at = 0; at < limit + 2048; at += block) {
            one.run(in, out);
            for (std::size_t n = 0; n < block; ++n) {
                for (std::size_t c = 0; c < 6; ++c) {
                    if (out[n * 6 + c] != 0) {
                        quiet_from = at + n + 1;
                    }
                }
            }
        }
        return {quiet_from, reached};
    }

    // A stage driven into its limit by full-scale noise and by a full-scale square at its corner,
    // and one whose states are set anywhere within the limit, return to an output of 0 on zero
    // input and stay there, at corners to 0.49 and Q to 100, from tables make() would refuse.
    // It prints the frames each took against the decay of its poles from the limit.
    //
    // @relation(CAT-SVF-027, scope=function)
    TYPED_TEST(svf_fixed_formats, ASaturatedStageComesBackToRest) {
        using sample = TypeParam;
        struct point {
            double f;
            double q;
        };
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<point>        grid      = {{0.1, 30.0}, {0.4, 100.0}};
        const std::vector<svf_response> responses = {svf_response::lowpass, svf_response::peak};
#else
        const std::vector<svf_response> responses = {svf_response::lowpass, svf_response::highpass,
                                                     svf_response::bandpass, svf_response::peak};
        const std::vector<point>        grid = {{1e-4, 0.5},   {1e-4, 5.0},    {1e-3, 30.0},  {0.01, 100.0}, {0.1, 0.5},
                                                {0.1, 30.0},   {0.1, 100.0},   {0.25, 100.0}, {0.4, 5.0},    {0.4, 100.0},
                                                {0.45, 100.0}, {0.49, 0.7071}, {0.49, 100.0}};
#endif
        std::printf("%s: frames from the drive's end to an output of 0 that stays, of the poles' decay from the "
                    "limit:\n",
                    format_name<sample>());
        std::printf("  corner   Q        response    reached   frames      decay       made?\n");
        std::uint32_t seed = 11;
        for (const point p : grid) {
            for (const svf_response r : responses) {
                const auto                 w       = words_of(r, p.f, p.q);
                const std::size_t          rest    = frames_to_rest(w[0] / 67108864.0, w[1] / 67108864.0);
                const catenae::svf_numbers numbers = {0.0f, 0.0f, rest, rest, 0.0f};
                const auto                 d       = catenae::svf_design<sample, 1>::from_table({w}, numbers);
                const bool        made  = catenae::svf_design<sample, 1>::make(spec<sample>(r, p.f, p.q)).has_value();
                const std::size_t drive = std::min<std::size_t>(4 * rest / 5, 1u << 17);
                const auto        back  = back_to_rest(d, p.f, drive, rest, ++seed);
                std::printf("  %-8g %-8g %-10s  %7.2f  %8zu    %8zu    %s\n", p.f, p.q, svf_reference::name_of(r),
                            back.second, back.first, rest, made ? "yes" : "no");
                EXPECT_LE(back.first, rest)
                    << format_name<sample>() << " " << svf_reference::name_of(r) << " at " << p.f << ", Q " << p.q;
                EXPECT_LE(back.second, 180.0);
            }
        }
    }

    // A design make() gives, at rest, gives an output of 0 from zero input after its tail and
    // holds it, its residue 0, from a history of full-scale noise.
    //
    // @relation(CAT-SVF-025, scope=function)
    TYPED_TEST(svf_fixed_formats, AfterItsTailTheOutputFromZeroInputIsItsResidue) {
        using sample = TypeParam;
        struct point {
            double       f;
            double       q;
            svf_response r;
        };
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<point> grid = {{0.1, 4.0, svf_response::peak}, {0.4, 0.7071, svf_response::lowpass}};
#else
        const std::vector<point> grid = {{1e-4, 0.7071, svf_response::lowpass}, {1e-3, 4.0, svf_response::bandpass},
                                         {0.01, 20.0, svf_response::peak},      {0.1, 0.5, svf_response::highpass},
                                         {0.1, 64.0, svf_response::notch},      {0.25, 10.0, svf_response::allpass},
                                         {0.4, 0.7071, svf_response::lowpass},  {0.49, 2.0, svf_response::highpass}};
#endif
        std::printf("%s: zero input after full-scale noise, for the tail and as long again:\n", format_name<sample>());
        std::printf("  corner   Q        response    tail        residue   largest output after it\n");
        for (const point p : grid) {
            const auto d = catenae::svf_design<sample, 1>::make(spec<sample>(p.r, p.f, p.q));
            ASSERT_TRUE(d.has_value()) << p.f << ", Q " << p.q;
            rig<sample, 2, 1>          one(*d);
            catenae_test::signal       noise(7);
            const std::size_t          block = 1024;
            std::vector<raw_t<sample>> in(block * 2);
            std::vector<raw_t<sample>> out;
            for (std::size_t at = 0; at < 8 * block; at += block) {
                for (raw_t<sample>& v : in) {
                    v = noise.next<raw_t<sample>>();
                }
                one.run(in, out);
            }
            std::fill(in.begin(), in.end(), raw_t<sample>{0});
            std::int64_t after = 0;
            for (std::size_t at = 0; at < 2 * d->tail_frames() + block; at += block) {
                one.run(in, out);
                if (at >= d->tail_frames()) {
                    for (const raw_t<sample> v : out) {
                        after = std::max<std::int64_t>(after, std::abs(static_cast<std::int64_t>(v)));
                    }
                }
            }
            std::printf("  %-8g %-8g %-10s  %8zu    %-8g  %lld\n", p.f, p.q, svf_reference::name_of(p.r),
                        d->tail_frames(), static_cast<double>(d->flush_residue()), static_cast<long long>(after));
            EXPECT_EQ(after, 0) << format_name<sample>() << " " << svf_reference::name_of(p.r) << " at " << p.f;
        }
    }

    // --- What make() accepts -----------------------------------------------------------------

    template <std::size_t Sections>
    bool accepted(svf_response r, double f, double q, double resonance, double gain_db = 0.0) {
        return catenae::svf_design<q31, Sections>::make(spec<q31>(r, f, q, gain_db, 0.0, resonance)).has_value();
    }

    /// The Qs and resonances the accepted set is tabled at.
    const std::vector<double> table_qs         = {1, 2, 4, 6, 8, 10, 15, 20, 25, 30, 40, 50, 60, 70, 80, 90, 100};
    const std::vector<double> table_resonances = {0, 0.5, 0.7, 0.8, 0.85, 0.9, 0.92, 0.94, 0.95, 0.96, 0.97, 0.98, 1};

    /// The largest Q of the table's that a section of `r` at `f` is accepted at, or 0: searched
    /// from the top, where a refused count stops early.
    inline double largest_q(svf_response r, double f, double gain_db = 0.0) {
        for (auto q = table_qs.rbegin(); q != table_qs.rend(); ++q) {
            if (accepted<1>(r, f, *q, 0.0, gain_db)) {
                return *q;
            }
        }
        return 0.0;
    }

    /// The largest resonance of the table's that a cascade of `r` at `f` is accepted at, or -1.
    template <std::size_t Sections>
    double largest_resonance(svf_response r, double f) {
        for (auto z = table_resonances.rbegin(); z != table_resonances.rend(); ++z) {
            if (accepted<Sections>(r, f, svf_reference::butter, *z)) {
                return *z;
            }
        }
        return -1.0;
    }

    // The accepted set, from make() in q31 (the words and the count are the same in each
    // format), printed and held to the card's tables: at one section the largest Q of the list
    // each corner takes, a bell's and a shelf's at +24 dB, and at two and four sections the
    // largest resonance. The emulated legs run the one-section row's last three corners.
    //
    // @relation(CAT-SVF-DESIGN-028, scope=function)
    TEST(svf_fixed, TheAcceptedSetIsItsTables) {
        struct corner {
            double f;
            double q;
        };
        const std::vector<corner> one = {{0.01, 100}, {0.1, 100}, {0.2, 100}, {0.25, 80}, {0.3, 80},
                                         {0.35, 60},  {0.4, 40},  {0.45, 20}, {0.48, 8},  {0.49, 4}};
        std::printf("the largest Q accepted at one section, any response but a bell or a shelf:\n");
        std::printf("  corner   Q\n");
        for (const corner c : one) {
#if defined(CATENAE_TEST_EMULATED)
            if (c.f < 0.45) { // a count at 0.01 is a second of a soft-float M4
                continue;
            }
#endif
            const double q = largest_q(svf_response::lowpass, c.f);
            std::printf("  %-8g %g\n", c.f, q);
            EXPECT_EQ(q, c.q) << c.f;
        }
#if !defined(CATENAE_TEST_EMULATED)
        const std::array<double, 4> few = {0.01, 0.1, 0.25, 0.4};
        struct boosted {
            svf_response          r;
            std::array<double, 4> q;
        };
        const std::array<boosted, 3> boosts = {{{svf_response::bell, {25, 25, 20, 10}},
                                                {svf_response::low_shelf, {100, 100, 100, 70}},
                                                {svf_response::high_shelf, {100, 100, 60, 20}}}};
        std::printf("at +24 dB, the largest Q at 0.01, 0.1, 0.25 and 0.4:\n");
        for (const boosted& b : boosts) {
            std::printf("  %-10s", svf_reference::name_of(b.r));
            for (std::size_t i = 0; i < few.size(); ++i) {
                const double q = largest_q(b.r, few[i], 24.0);
                std::printf("  %5g", q);
                EXPECT_EQ(q, b.q[i]) << svf_reference::name_of(b.r) << " at " << few[i];
            }
            std::printf("\n");
        }
        struct cascade {
            svf_response          r;
            std::array<double, 4> two;
            std::array<double, 4> four;
        };
        const std::array<cascade, 6> cascades = {{
            {svf_response::lowpass, {1, 1, 1, 0.98}, {1, 1, 1, 1}},
            {svf_response::highpass, {1, 1, 1, 0.98}, {1, 1, 1, 1}},
            {svf_response::bandpass, {1, 1, 1, 0.98}, {1, 1, 1, 1}},
            {svf_response::notch, {1, 1, 1, 1}, {1, 1, 1, 1}},
            {svf_response::allpass, {1, 1, 0.98, 0.96}, {1, 1, 0.97, 0.92}},
            {svf_response::peak, {1, 1, 0.98, 0.96}, {0.95, 0.95, 0.92, 0.85}},
        }};
        std::printf("the largest resonance at 0.01, 0.1, 0.25 and 0.4:\n");
        std::printf("  response    two sections                four sections\n");
        for (const cascade& c : cascades) {
            std::printf("  %-10s ", svf_reference::name_of(c.r));
            for (std::size_t i = 0; i < few.size(); ++i) {
                const double z = largest_resonance<2>(c.r, few[i]);
                std::printf(" %5g", z);
                EXPECT_EQ(z, c.two[i]) << svf_reference::name_of(c.r) << " at " << few[i] << ", two sections";
            }
            std::printf("      ");
            for (std::size_t i = 0; i < few.size(); ++i) {
                const double z = largest_resonance<4>(c.r, few[i]);
                std::printf(" %5g", z);
                EXPECT_EQ(z, c.four[i]) << svf_reference::name_of(c.r) << " at " << few[i] << ", four sections";
            }
            std::printf("\n");
        }
#endif
    }

    // --- Each accepted design's worst input --------------------------------------------------

    /// The largest a state of a one-section q31 stage reaches when driven by the input that
    /// reaches each state most: full scale with the sign of that state's impulse response,
    /// reversed, over the design's practical tail. In full scales.
    inline double worst_input_reach(const catenae::svf_design<q31, 1>& d) {
        const std::size_t         n = d.practical_tail_frames();
        std::vector<std::int64_t> h1(n);
        std::vector<std::int64_t> h2(n);
        {
            rig<q31, 1, 1>          one(d);
            std::vector<raw_t<q31>> in(1);
            std::vector<raw_t<q31>> out;
            for (std::size_t i = 0; i < n; ++i) {
                in[0] = i == 0 ? most<q31> : 0;
                one.run(in, out);
                h1[i] = one.st.ic[0][0][0];
                h2[i] = one.st.ic[0][0][1];
            }
        }
        double reach = 0.0;
        for (const std::vector<std::int64_t>* h : {&h1, &h2}) {
            rig<q31, 1, 1>          one(d);
            std::vector<raw_t<q31>> in(n);
            std::vector<raw_t<q31>> out;
            for (std::size_t i = 0; i < n; ++i) {
                in[i] = (*h)[n - 1 - i] >= 0 ? most<q31> : least<q31>;
            }
            one.run(in, out);
            reach = std::max(reach, one.largest_state(0));
        }
        return reach;
    }

    // Each design make() accepts at the edge of the accepted set, at one section, driven by its
    // own worst input, keeps its states within the limit; it prints how near they come.
    //
    // @relation(CAT-SVF-DESIGN-027, scope=function)
    TEST(svf_fixed, NoAcceptedDesignSaturatesOnItsWorstInput) {
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<double> corners = {0.45, 0.49};
#else
        const std::vector<double> corners = {0.01, 0.1, 0.25, 0.3, 0.4, 0.45, 0.48, 0.49};
#endif
        std::printf("the largest state on the worst input of the largest Q accepted at one section, of the limit:\n");
        std::printf("  corner   Q      reached (full scales)   of 180\n");
        for (const double f : corners) {
            const double edge = largest_q(svf_response::lowpass, f);
            ASSERT_GT(edge, 0.0) << f;
            const auto d = catenae::svf_design<q31, 1>::make(spec<q31>(svf_response::lowpass, f, edge));
            ASSERT_TRUE(d.has_value());
            const double reach = worst_input_reach(*d);
            std::printf("  %-8g %-6g %10.3f              %.4f\n", f, edge, reach, reach / 180.0);
            EXPECT_LT(reach, 180.0) << f << ", Q " << edge;
        }
    }

} // namespace
