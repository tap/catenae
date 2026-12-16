/// @file test_delay_line_limits.cpp
/// @brief The limits the delay line's card states, each measured on its output
/// (include/catenae/delay_line.h; docs/design/caller_storage.md section 4.6).
//
// Copyright 2026 Timothy Place

#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/delay_line.h"
#include "catenae_test/check_trap.h"
#include "delay_line_support.h"

namespace {

    using catenae::delay_line;
    using catenae::delay_line_design;
    using catenae::delay_read;
    using delay_line_support::noise;
    using delay_line_support::step;
    using delay_line_support::through;

    constexpr auto calls_of_64 = [](std::size_t) { return std::size_t{64}; };

    /// Whether two values are the same bits.
    template <typename S>
    bool same(S a, S b) {
        return std::memcmp(&a, &b, sizeof(S)) == 0;
    }

    /// A stage and its state run directly, its backing its own.
    template <typename Line>
    struct bare {
        using sample = typename Line::input_port::value_type;

        explicit bare(const Line& stage0)
        : stage(stage0)
        , line(stage0.backing_size()) {
            stage.reset(st, catenae::span<sample>(line.data(), line.size()));
        }

        std::vector<sample> run(const std::vector<sample>& in) {
            std::vector<sample> out(in.size());
            static_cast<void>(stage.run(st, ws, catenae::span<const sample>(in.data(), in.size()),
                                        catenae::span<sample>(out.data(), out.size())));
            return out;
        }

        Line                  stage;
        std::vector<sample>   line;
        typename Line::state  st{};
        catenae::no_workspace ws{};
    };


    // @relation(CAT-DELAY-LINE-014, scope=function)
    TEST(delay_line_limits, AFadeIsACombWhileItLasts) {
        // Two uncorrelated reads of noise at the middle of a fade of 4096: the linear law leaves
        // them 3.01 dB down, the mean of (1 - g)^2 + g^2 over the middle 256 frames.
        using line                = delay_line<float, 8, delay_read::truncated>;
        constexpr std::size_t ch  = 8;
        double                law = 0.0;
        for (std::size_t k = 1920; k < 2176; ++k) {
            const double g = static_cast<double>(k) / 4096.0;
            law += ((1.0 - g) * (1.0 - g)) + (g * g);
        }
        law = 10.0 * std::log10(law / 256.0);
        EXPECT_NEAR(law, -3.005, 0.001);
        double out_power = 0.0;
        double in_power  = 0.0;
        for (std::uint32_t trial = 0; trial < 16; ++trial) {
            const std::vector<step> steps{{0, 100, 0.0, 0}, {4000, 3000, 0.0, 4096}};
            const auto              in  = noise<float>(ch * 8200, 31u + trial);
            const auto              c   = catenae::chain(*line::from_spec({100, 0.0f, 3000, 0}));
            const auto              out = through<line>(c, steps, 3000, in, calls_of_64);
            for (std::size_t f = 4000 + 1919; f < 4000 + 2175; ++f) { // frames k = 1920 to 2175 of the fade
                for (std::size_t j = 0; j < ch; ++j) {
                    out_power += static_cast<double>(out[(f * ch) + j]) * static_cast<double>(out[(f * ch) + j]);
                    in_power += static_cast<double>(in[(f * ch) + j]) * static_cast<double>(in[(f * ch) + j]);
                }
            }
        }
        EXPECT_NEAR(10.0 * std::log10(out_power / in_power), law, 0.15);
        // Two reads half a period of a tone apart leave |1 - 2g| of it: within the law over the
        // middle 128 frames.
        using one = delay_line<float, 1, delay_read::truncated>;
        std::vector<float> tone(9000);
        for (std::size_t n = 0; n < tone.size(); ++n) {
            tone[n] = static_cast<float>(std::cos(2.0 * 3.14159265358979323846 * static_cast<double>(n) / 64.0));
        }
        const std::vector<step> steps{{0, 100, 0.0, 0}, {4000, 132, 0.0, 4096}};
        const auto              out =
            through<one>(catenae::chain(*one::from_spec({100, 0.0f, 3000, 0})), steps, 3000, tone, calls_of_64);
        double most_law = 0.0;
        double most_out = 0.0;
        for (std::size_t k = 1984; k < 2112; ++k) {
            const double g = static_cast<double>(k) / 4096.0;
            most_law       = std::max(most_law, std::fabs(1.0 - (2.0 * g)));
            most_out       = std::max(most_out, std::fabs(static_cast<double>(out[4000 + k - 1])));
        }
        EXPECT_LE(most_out, most_law + 1e-6);
        EXPECT_GT(most_out, 0.0);
    }


    // @relation(CAT-DELAY-LINE-015, scope=function)
    TEST(delay_line_limits, AFadeOfNoFramesClicksAndALongOneSteps) {
        // A jump between two reads of a tone moves the output by more than any frame at rest.
        using one = delay_line<float, 1, delay_read::truncated>;
        std::vector<float> tone(2000);
        for (std::size_t n = 0; n < tone.size(); ++n) {
            tone[n] = static_cast<float>(std::sin(2.0 * 3.14159265358979323846 * static_cast<double>(n) / 200.0));
        }
        const std::vector<step> steps{{0, 10, 0.0, 0}, {1000, 110, 0.0, 0}};
        const auto              out =
            through<one>(catenae::chain(*one::from_spec({10, 0.0f, 200, 0})), steps, 200, tone, calls_of_64);
        float at_rest = 0.0f;
        for (std::size_t n = 300; n < 1000; ++n) {
            at_rest = std::max(at_rest, std::fabs(out[n] - out[n - 1]));
        }
        EXPECT_GT(std::fabs(out[1000] - out[999]), 10.0f * at_rest);
        // Past 2^24 frames float(k) is a staircase: two frames of a fade take one gain. A state
        // brought to frame 2^24 - 2 of a fade from a read of 0 to a read of 1, its output g.
        bare<one> b(*one::from_spec({0, 0.0f, 10, 0}));
        b.st.phase           = one::two_reads;
        b.st.done            = 16777214u;
        b.st.fade            = 16777300u;
        b.st.inverse         = 1.0f / 16777300.0f;
        b.st.reads[0]        = b.stage.design().read();
        b.st.reads[0].frames = 5;                                  // the frames before the reset: 0
        b.st.reads[1]        = b.stage.design().read();            // the frame just written: 1
        const auto y         = b.run(std::vector<float>(4, 1.0f)); // g at 2^24 - 1, 2^24, 2^24 + 1, 2^24 + 2
        EXPECT_FALSE(same(y[0], y[1]));
        EXPECT_TRUE(same(y[1], y[2]));
        EXPECT_FALSE(same(y[2], y[3]));
    }


    /// The amplitude, in dB, of a tone at `nu` of Nyquist through `d`, over 2000 frames, which
    /// hold whole periods of it.
    template <delay_read Read>
    double response_db(double nu) {
        using line            = delay_line<double, 1, Read>;
        const auto          c = catenae::chain(*line::from_spec({10, 0.5, 20, 0}));
        std::vector<double> in(2100);
        for (std::size_t n = 0; n < in.size(); ++n) {
            in[n] = std::cos(3.14159265358979323846 * nu * static_cast<double>(n));
        }
        const std::vector<step> steps{{0, 10, 0.5, 0}};
        const auto              out = through<line>(c, steps, 20, in, calls_of_64);
        std::complex<double>    sum{};
        for (std::size_t n = 100; n < 2100; ++n) {
            sum += out[n] * std::polar(1.0, -3.14159265358979323846 * nu * static_cast<double>(n));
        }
        return 20.0 * std::log10(2.0 * std::abs(sum) / 2000.0);
    }


    // @relation(CAT-DELAY-LINE-016, scope=function)
    TEST(delay_line_limits, AnInterpolatedReadIsALowPass) {
        const double nu[]      = {0.1, 0.25, 0.5, 0.75, 0.9};
        const double linear[]  = {-0.108, -0.688, -3.010, -8.343, -16.113};
        const double hermite[] = {-0.002, -0.074, -1.072, -5.256, -12.663};
        for (std::size_t i = 0; i < 5; ++i) {
            EXPECT_NEAR(response_db<delay_read::linear>(nu[i]), linear[i], 0.0015) << nu[i];
            EXPECT_NEAR(response_db<delay_read::hermite>(nu[i]), hermite[i], 0.0015) << nu[i];
        }
    }


    // @relation(CAT-DELAY-LINE-017, scope=function)
    TEST(delay_line_limits, HermitesReadOvershoots) {
        // The sum of its weights' magnitudes is at most 5/4, at a half.
        float most = 0.0f;
        for (int i = 0; i < 1000; ++i) {
            const auto w =
                delay_line_design<float, delay_read::hermite>::from_spec({1, static_cast<float>(i) / 1000.0f, 4, 0})
                    ->read()
                    .weights;
            most = std::max(most, std::fabs(w[0]) + std::fabs(w[1]) + std::fabs(w[2]) + std::fabs(w[3]));
        }
        EXPECT_TRUE(same(most, 1.25f));
        // -1, 1, 1, -1, oldest first, at a half reads 1.25.
        using line = delay_line<float, 1>;
        bare<line> b(*line::from_spec({1, 0.5f, 4, 0}));
        const auto y = b.run({-1.0f, 1.0f, 1.0f, -1.0f});
        EXPECT_TRUE(same(y[3], 1.25f));
    }


    /// The frames not a number when one is fed at frame 2000, the stage at rest, in two reads or
    /// in three, the reads 10, 200 and 400 frames.
    template <delay_read Read>
    std::size_t spoiled(int reads) {
        using line          = delay_line<float, 1, Read>;
        const float       f = Read == delay_read::truncated ? 0.0f : 0.37f;
        const double      d = static_cast<double>(f);
        std::vector<step> steps{{0, 10, d, 0}};
        if (reads >= 2) {
            steps.push_back({1000, 200, d, 4000});
        }
        if (reads >= 3) {
            steps.push_back({1010, 400, d, 4000});
        }
        std::vector<float> in(3000, 0.25f);
        in[2000]        = std::numeric_limits<float>::quiet_NaN();
        const auto  out = through<line>(catenae::chain(*line::from_spec({10, f, 500, 0})), steps, 500, in, calls_of_64);
        std::size_t n   = 0;
        for (const float v : out) {
            n += std::isnan(v) ? 1u : 0u;
        }
        return n;
    }


    // @relation(CAT-DELAY-LINE-018, scope=function)
    TEST(delay_line_limits, AValueNotFiniteSpoilsEachFrameThatReadsIt) {
        EXPECT_EQ(spoiled<delay_read::truncated>(1), 1u);
        EXPECT_EQ(spoiled<delay_read::truncated>(2), 2u);
        EXPECT_EQ(spoiled<delay_read::truncated>(3), 3u);
        EXPECT_EQ(spoiled<delay_read::linear>(1), 2u);
        EXPECT_EQ(spoiled<delay_read::linear>(2), 4u);
        EXPECT_EQ(spoiled<delay_read::linear>(3), 6u);
        EXPECT_EQ(spoiled<delay_read::hermite>(1), 4u);
        EXPECT_EQ(spoiled<delay_read::hermite>(2), 8u);
        EXPECT_EQ(spoiled<delay_read::hermite>(3), 12u);
    }


    // @relation(CAT-DELAY-LINE-019, scope=function)
    TEST(delay_line_limits, HermiteAtAFractionOfNoneIsTheTruncatedReadForFiniteInput) {
        using hermite   = delay_line<float, 2>;
        using truncated = delay_line<float, 2, delay_read::truncated>;
        bare<hermite>   h(*hermite::from_spec({100, 0.0f, 400, 64}));
        bare<truncated> t(*truncated::from_spec({100, 0.0f, 400, 64}));
        const auto      in = noise<float>(2 * 6400, 17u);
        EXPECT_TRUE(delay_line_support::same_bits(h.run(in), t.run(in)));
        // But -0 reads as +0, and an infinity makes not a number in the three frames around it.
        bare<hermite>      h2(*hermite::from_spec({1, 0.0f, 4, 0}));
        std::vector<float> z(2 * 8, -0.0f);
        z[2 * 3]     = std::numeric_limits<float>::infinity();
        const auto y = h2.run(z);
        EXPECT_TRUE(same(y[3], 0.0f)); // frame 1, channel 1
        std::size_t nans = 0;
        for (std::size_t f = 0; f < 8; ++f) {
            nans += std::isnan(y[f * 2]) ? 1u : 0u;
        }
        EXPECT_EQ(nans, 3u);
        EXPECT_TRUE(std::isinf(y[2 * 4]));
    }


    // @relation(CAT-DELAY-LINE-020, scope=function)
    TEST(delay_line_limits, ItsDeviationIsLargerAboveHalfOfNyquist) {
        // At 0.9 of Nyquist, from the design's weights in long double: 0.2165, 0.6816 and 1.3078
        // frames at 0.1, 0.25 and 0.37, above what the design states to half of Nyquist.
        const double fractions[] = {0.1, 0.25, 0.37};
        const double above[]     = {0.2165, 0.6816, 1.3078};
        for (std::size_t i = 0; i < 3; ++i) {
            const auto        d  = delay_line_design<double, delay_read::hermite>::from_spec({10, fractions[i], 20, 0});
            const auto&       w  = d->read().weights;
            const long double om = 0.9L * 3.14159265358979323846264338327950288L;
            std::complex<long double> num{};
            std::complex<long double> den{};
            for (std::size_t j = 0; j < 4; ++j) {
                const long double m = static_cast<long double>(3 - j);
                num += m * static_cast<long double>(w[j]) * std::polar(1.0L, -om * m);
                den += static_cast<long double>(w[j]) * std::polar(1.0L, -om * m);
            }
            const long double away = (num / den).real() - 1.0L - static_cast<long double>(fractions[i]);
            EXPECT_NEAR(static_cast<double>(std::fabs(away)), above[i], 1e-4) << fractions[i];
            EXPECT_GT(std::fabs(static_cast<double>(away)), d->deviation());
        }
    }


    // @relation(CAT-DELAY-LINE-021, scope=function)
    TEST(delay_line_limits, AtTheBoundaryALongestNotTheOneBoundLeavesTheDesignsNumbers) {
        using line           = delay_line<float, 1, delay_read::truncated>;
        auto               c = catenae::chain(*line::from_spec({100, 0.0f, 1000, 0}));
        auto               m = std::make_unique<catenae::memory_of<decltype(c)>>();
        std::vector<float> backing(c.backing_sizes()[0]);
        c.reset(*m, catenae::backing<line>(backing));
        catenae::apply_design<line>(c, *line::design_type::from_spec({2000, 0.0f, 2000, 0}));
        // The latency and the tails read the design's 2000 frames ...
        EXPECT_FLOAT_EQ(c.stage<0>().latency().nominal, 2000.0f);
        EXPECT_EQ(c.tail_frames(), 2001u);
        std::vector<float> in(3000, 0.0f);
        in[0] = 1.0f;
        std::vector<float> out(in.size());
        if (catenae::detail::k_audit_level) {
            CATENAE_EXPECT_CHECK(
                catenae::check::backing_changed,
                static_cast<void>(c.process(*m, catenae::span<const float>(in), catenae::span<float>(out))));
            return;
        }
        // ... while the impulse leaves 1000 frames late, the longest the line was bound with.
        static_cast<void>(c.process(*m, catenae::span<const float>(in), catenae::span<float>(out)));
        EXPECT_TRUE(same(out[1000], 1.0f));
        EXPECT_TRUE(same(out[2000], 0.0f));
    }


    // @relation(CAT-DELAY-LINE-022, scope=function)
    TEST(delay_line_limits, ACopyOfAStateIsNotASecondDelay) {
        // The copy views the same line: frames it writes over the original's, the original reads.
        using line = delay_line<float, 1, delay_read::truncated>;
        bare<line>  b(*line::from_spec({4, 0.0f, 8, 0}));
        line::state copy = b.st;
        static_cast<void>(b.run(std::vector<float>(4, 0.0f)));
        std::vector<float> ones(4, 1.0f);
        std::vector<float> out(4);
        static_cast<void>(
            b.stage.run(copy, b.ws, catenae::span<const float>(ones.data(), 4), catenae::span<float>(out.data(), 4)));
        const auto y = b.run(std::vector<float>(4, 0.0f));
        for (std::size_t n = 0; n < 4; ++n) {
            EXPECT_TRUE(same(y[n], 1.0f)) << n; // a second delay would read its own zeros
        }
    }


    // @relation(CAT-DELAY-LINE-023, scope=function)
    TEST(delay_line_limits, ItHasNoFeedback) {
        // An impulse comes out once, as the read's weights, and never again.
        using line = delay_line<float, 1>;
        bare<line>         b(*line::from_spec({7, 0.37f, 10, 0}));
        std::vector<float> in(200, 0.0f);
        in[0]         = 1.0f;
        const auto  y = b.run(in);
        const auto& w = b.stage.design().read().weights;
        for (std::size_t n = 0; n < y.size(); ++n) {
            const float want = n >= 6 && n <= 9 ? w[9 - n] : 0.0f;
            EXPECT_TRUE(same(y[n], want)) << n;
        }
    }

} // namespace
