/// @file test_delay_line_fixed.cpp
/// @brief The delay line in q15, q31 and Q4.27: its designer in integers, every read and fade bit
/// for bit against a model written again from the requirements, a constant, the fixed delay, any
/// split, the deviation, the floor against `double` and the overshoot's saturation
/// (include/catenae/delay_line.h).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/delay.h"
#include "catenae/delay_line.h"
#include "catenae/gain.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "delay_line_support.h"

namespace {

    using catenae::delay_line;
    using catenae::delay_line_spec;
    using catenae::delay_read;
    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using catenae::storage_t;
    using delay_line_support::same_bits;
    using delay_line_support::step;
    using delay_line_support::through;
    using delay_line_support::word_of;

    /// Calls of 0 to 80 frames, from a sequence of their own.
    struct random_calls {
        std::uint32_t seed = 5u;

        std::size_t operator()(std::size_t) {
            seed = (seed * 1664525u) + 1013904223u;
            return (seed >> 8) % 81u;
        }
    };

    /// Calls of 37 frames.
    constexpr auto calls_of_37 = [](std::size_t) { return std::size_t{37}; };

    /// One whole, 2^F, of the format `S`.
    template <typename S>
    constexpr double whole = static_cast<double>(std::int64_t{1} << catenae::format_traits<S>::fraction_bits);

    /// `n` words from a linear congruential sequence of `seed`: over the whole word where `amplitude`
    /// is 0, else uniform on [-amplitude, amplitude) of the format's whole.
    template <typename S>
    std::vector<storage_t<S>> words(std::size_t n, std::uint32_t seed, double amplitude) {
        using word = storage_t<S>;
        std::vector<word> out(n);
        for (word& v : out) {
            seed = (seed * 1664525u) + 1013904223u;
            if (amplitude > 0.0) {
                const double u = (static_cast<double>(seed >> 8) / 8388608.0) - 1.0;
                v              = static_cast<word>(std::floor(u * amplitude * whole<S>));
            }
            else {
                const std::int64_t centred = static_cast<std::int64_t>(seed) - 0x80000000LL;
                v = static_cast<word>(catenae::shift_right(centred, 31 - std::numeric_limits<word>::digits));
            }
        }
        return out;
    }

    /// floor(d g / 2^32), from the sign and the magnitude of `d`: written apart from the stage's
    /// floor of two's complement.
    std::int64_t gained(std::int64_t d, std::uint32_t g) {
        const bool          negative = d < 0;
        const std::uint64_t m        = negative ? 0u - static_cast<std::uint64_t>(d) : static_cast<std::uint64_t>(d);
        const std::uint64_t hi       = (m >> 32u) * g;
        const std::uint64_t lo       = (m & 0xFFFFFFFFu) * g;
        const std::uint64_t down     = hi + (lo >> 32u);
        const bool          inexact  = (lo & 0xFFFFFFFFu) != 0u;
        return negative ? -static_cast<std::int64_t>(down + (inexact ? 1u : 0u)) : static_cast<std::int64_t>(down);
    }

    /// floor(v / 2^30), from the sign and the magnitude.
    std::int64_t down_30(std::int64_t v) {
        if (v >= 0) {
            return v / (std::int64_t{1} << 30);
        }
        const std::int64_t m = -v;
        return -((m + (std::int64_t{1} << 30) - 1) / (std::int64_t{1} << 30));
    }

    /// The weights in Q1.30 of the requirement, from `q` / 2^32.
    std::vector<std::int64_t> weights_of(delay_read read, std::uint32_t q) {
        const std::int64_t one = std::int64_t{1} << 30;
        if (read == delay_read::truncated) {
            return {one};
        }
        if (read == delay_read::linear) {
            const std::int64_t f = (static_cast<std::int64_t>(q) + 2) / 4;
            return {f, one - f};
        }
        // f, f^2 and f^3 in Q0.32, each rounded half up.
        const auto         f        = static_cast<std::uint64_t>(q);
        const auto         f2u      = ((f * f) + 0x80000000u) >> 32u;
        const auto         f3u      = ((f2u * f) + 0x80000000u) >> 32u;
        const auto         f1       = static_cast<std::int64_t>(f);
        const auto         f2       = static_cast<std::int64_t>(f2u);
        const auto         f3       = static_cast<std::int64_t>(f3u);
        const std::int64_t twice[4] = {f3 - f2, f1 + (4 * f2) - (3 * f3), (std::int64_t{2} << 32) - (5 * f2) + (3 * f3),
                                       (2 * f2) - f1 - f3};
        std::vector<std::int64_t> w;
        for (const std::int64_t t : twice) {
            w.push_back(down_30((t + 4) * (std::int64_t{1} << 27))); // (t + 4) / 8, floored
        }
        std::size_t largest = 0;
        for (std::size_t j = 1; j < 4u; ++j) {
            if (std::llabs(w[j]) > std::llabs(w[largest])) {
                largest = j;
            }
        }
        w[largest] += one - (w[0] + w[1] + w[2] + w[3]);
        return w;
    }

    /// The delay line in fixed point as its requirements say, over every frame it was given and no
    /// ring: each read's exact sum, the fade on the sums with `g = floor(k 2^32 / L)` from a
    /// division, and one rounding, half up, saturated to the word.
    template <typename S>
    class fixed_model {
      public:
        using word = storage_t<S>;

        fixed_model(delay_read read, std::size_t ch, const step& first)
        : m_read(read)
        , m_ch(ch)
        , m_reads{{first.frames, word_of(first.fraction)}, {}, {}} {}

        void run(const step& next, const std::vector<word>& in, std::vector<word>& out) {
            take(next);
            for (std::size_t f = 0; f < in.size() / m_ch; ++f) {
                const std::size_t n = m_x.size() / m_ch;
                for (std::size_t c = 0; c < m_ch; ++c) {
                    m_x.push_back(in[(f * m_ch) + c]);
                }
                std::uint32_t g = 0;
                if (m_phase != 0) {
                    m_done += 1;
                    g = static_cast<std::uint32_t>((std::uint64_t{m_done} << 32u) / m_fade);
                }
                for (std::size_t c = 0; c < m_ch; ++c) {
                    const std::int64_t a = sum(m_reads[0], n, c);
                    std::int64_t       y = a;
                    if (m_phase != 0 && m_done == m_fade) {
                        y = sum(m_reads[m_phase], n, c);
                    }
                    else if (m_phase == 1) {
                        y = a + gained(sum(m_reads[1], n, c) - a, g);
                    }
                    else if (m_phase == 2) {
                        const std::int64_t blend = a + gained(sum(m_reads[1], n, c) - a, m_held);
                        y                        = blend + gained(sum(m_reads[2], n, c) - blend, g);
                    }
                    const std::int64_t r = down_30(y + (std::int64_t{1} << 29));
                    out.push_back(static_cast<word>(
                        std::min<std::int64_t>(std::max<std::int64_t>(r, std::numeric_limits<word>::min()),
                                               std::numeric_limits<word>::max())));
                }
                if (m_phase != 0 && m_done == m_fade) {
                    m_reads[0] = m_reads[m_phase];
                    m_phase    = 0;
                    take(next);
                }
            }
        }

      private:
        struct timed {
            std::uint32_t frames;
            std::uint32_t q;
        };

        std::int64_t sum(const timed& r, std::size_t n, std::size_t c) const {
            const std::vector<std::int64_t> w = weights_of(m_read, r.q);
            // The oldest frame read: d back for truncated, d + 1 for linear, d + 2 for Hermite.
            const std::size_t lead = w.size() == 4u ? 2u : w.size() - 1u;
            std::int64_t      y    = 0;
            for (std::size_t j = 0; j < w.size(); ++j) {
                const auto i = static_cast<std::int64_t>(n) - static_cast<std::int64_t>(r.frames + lead)
                               + static_cast<std::int64_t>(j);
                const std::int64_t x = i < 0 ? 0 : m_x[(static_cast<std::size_t>(i) * m_ch) + c];
                y += w[j] * x;
            }
            return y;
        }

        void take(const step& s) {
            const timed next{s.frames, word_of(s.fraction)};
            const auto  same = [](const timed& a, const timed& b) { return a.frames == b.frames && a.q == b.q; };
            if (m_phase == 0) {
                if (same(m_reads[0], next)) {
                    return;
                }
                if (s.fade == 0) {
                    m_reads[0] = next;
                    return;
                }
                m_reads[1] = next;
                m_phase    = 1;
            }
            else if (m_phase == 1) {
                if (same(m_reads[1], next)) {
                    return;
                }
                if (s.fade == 0) {
                    m_reads[0] = next;
                    m_phase    = 0;
                    return;
                }
                m_held     = static_cast<std::uint32_t>((std::uint64_t{m_done} << 32u) / m_fade);
                m_reads[2] = next;
                m_phase    = 2;
            }
            else {
                return;
            }
            m_done = 0;
            m_fade = s.fade;
        }

        delay_read        m_read;
        std::size_t       m_ch;
        timed             m_reads[3];
        std::vector<word> m_x;
        int               m_phase = 0;
        std::uint32_t     m_done  = 0;
        std::uint32_t     m_fade  = 0;
        std::uint32_t     m_held  = 0;
    };

    /// The model's output for `in`, the steps' designs at their frames.
    template <typename S>
    std::vector<storage_t<S>> modelled(delay_read read, std::size_t ch, const std::vector<step>& steps,
                                       const std::vector<storage_t<S>>& in) {
        fixed_model<S>            m(read, ch, steps[0]);
        std::vector<storage_t<S>> out;
        const std::size_t         frames = in.size() / ch;
        std::size_t               at     = 0;
        for (std::size_t i = 0; i < steps.size(); ++i) {
            const std::size_t         stop = i + 1 < steps.size() ? steps[i + 1].at : frames;
            std::vector<storage_t<S>> part(in.begin() + static_cast<std::ptrdiff_t>(at * ch),
                                           in.begin() + static_cast<std::ptrdiff_t>(stop * ch));
            m.run(steps[i], part, out);
            at = stop;
        }
        return out;
    }

    /// A delay line type's format and read.
    template <typename Line>
    struct line_of;

    template <typename S, std::size_t Ch, delay_read Read>
    struct line_of<delay_line<S, Ch, Read>> {
        using format                     = S;
        static constexpr delay_read read = Read;
    };

    template <typename Line>
    constexpr delay_read read_of = line_of<Line>::read;

    /// `in` through the delay line `Line` over `steps`, cut by `cut`.
    template <typename Line, typename Cut>
    std::vector<typename Line::input_port::value_type>
    run_line(const std::vector<step>& steps, std::uint32_t longest,
             const std::vector<typename Line::input_port::value_type>& in, Cut cut) {
        const auto first = delay_line_support::design_of<typename Line::design_type>(steps[0], longest);
        return through<Line>(catenae::chain(Line(first)), steps, longest, in, cut);
    }

    /// Whether the delay line `Line` over `steps` is the model bit for bit, in full-scale noise.
    template <typename Line>
    bool is_the_model(const std::vector<step>& steps, std::uint32_t longest, std::size_t frames, std::uint32_t seed) {
        using format              = typename line_of<Line>::format;
        constexpr std::size_t ch  = Line::input_port::channels;
        const auto            in  = words<format>(frames * ch, seed, 0.0);
        const auto            got = run_line<Line>(steps, longest, in, random_calls{});
        return same_bits(got, modelled<format>(read_of<Line>, ch, steps, in));
    }


    template <typename S>
    class delay_line_fixed : public ::testing::Test {};

    using formats = ::testing::Types<q15, q31, q4_27>;
    TYPED_TEST_SUITE(delay_line_fixed, formats, );


    // @relation(CAT-DELAY-LINE-024, scope=function)
    TYPED_TEST(delay_line_fixed, FromSpecMakesItsDesignInIntegers) {
        using format = TypeParam;
        // In a constant expression, and refusing what it cannot make.
        constexpr auto made =
            catenae::delay_line_design<format, delay_read::hermite>::from_spec({5, 0x80000000u, 64, 48});
        static_assert(made.has_value(), "a design in a constant expression");
        EXPECT_EQ(made->inverse_fade(), 89478485u); // floor(2^32 / 48)
        EXPECT_EQ(made->inverse_fade_remainder(), 16u);
        using truncated = catenae::delay_line_design<format, delay_read::truncated>;
        EXPECT_EQ(truncated::from_spec({5, 1u, 64, 0}).error(), catenae::status::invalid_argument);
        EXPECT_TRUE(truncated::from_spec({5, 0u, 64, 0}).has_value());
        using hermite = catenae::delay_line_design<format, delay_read::hermite>;
        EXPECT_EQ(hermite::from_spec({0, 0u, 64, 0}).error(), catenae::status::out_of_range);
        EXPECT_EQ(hermite::from_spec({65, 0u, 64, 0}).error(), catenae::status::out_of_range);
        EXPECT_EQ(hermite::from_spec({1, 0u, 0xFFFFFFFDu, 0}).error(), catenae::status::out_of_range);
        EXPECT_TRUE(hermite::from_spec({1, 0xFFFFFFFFu, 0xFFFFFFFCu, 0}).has_value());
        // A fade of 0 or 1 frames takes no gain; 2^32 / L is exact at a power of two.
        EXPECT_EQ(hermite::from_spec({1, 0u, 4, 1})->inverse_fade(), 0u);
        EXPECT_EQ(hermite::from_spec({1, 0u, 4, 2})->inverse_fade(), 0x80000000u);
        EXPECT_EQ(hermite::from_spec({1, 0u, 4, 2})->inverse_fade_remainder(), 0u);
        EXPECT_EQ(hermite::from_spec({1, 0u, 4, 48000})->inverse_fade(), 89478u);
        EXPECT_EQ(hermite::from_spec({1, 0u, 4, 48000})->inverse_fade_remainder(), 23296u);
        EXPECT_EQ(hermite::from_spec({1, 0u, 4, 0xFFFFFFFFu})->inverse_fade(), 1u);
        EXPECT_EQ(hermite::from_spec({1, 0u, 4, 0xFFFFFFFFu})->inverse_fade_remainder(), 1u);
    }


    // @relation(CAT-DELAY-LINE-024, scope=function)
    TEST(delay_line_fixed_design, TheWeightsAreTheIntegerMethodAndSumToOne) {
        std::vector<std::uint32_t> qs{0u, 1u, 2u, 3u, 0x40000000u, 0x80000000u, 0xC0000000u, 0xFFFFFFFEu, 0xFFFFFFFFu};
        std::uint32_t              seed = 11u;
        for (int i = 0; i < 4000; ++i) {
            seed = (seed * 1664525u) + 1013904223u;
            qs.push_back(seed);
        }
        long double most = 0.0L;
        for (const std::uint32_t q : qs) {
            const auto   lin      = *catenae::delay_line_design<q31, delay_read::linear>::from_spec({1, q, 4, 0});
            const auto   her      = *catenae::delay_line_design<q15, delay_read::hermite>::from_spec({1, q, 4, 0});
            const auto   want_lin = weights_of(delay_read::linear, q);
            const auto   want_her = weights_of(delay_read::hermite, q);
            std::int64_t sum_lin  = 0;
            std::int64_t sum_her  = 0;
            for (std::size_t j = 0; j < 2u; ++j) {
                EXPECT_EQ(lin.read().weights[j], want_lin[j]) << q;
                sum_lin += lin.read().weights[j];
            }
            const long double f = static_cast<long double>(q) / 4294967296.0L;
            for (std::size_t j = 0; j < 4u; ++j) {
                EXPECT_EQ(her.read().weights[j], want_her[j]) << q;
                sum_her += her.read().weights[j];
                // Keys' kernel at the distance of the weight's frame from the read.
                const long double keys = delay_line_support::keys((static_cast<long double>(j) - 2.0L) + f);
                const long double away =
                    std::fabs(static_cast<long double>(her.read().weights[j]) - (keys * 1073741824.0L));
                most = std::max(most, away);
            }
            EXPECT_EQ(sum_lin, std::int64_t{1} << 30) << q;
            EXPECT_EQ(sum_her, std::int64_t{1} << 30) << q;
        }
        // Each Hermite weight within 2 of its last bits of Keys' value.
        EXPECT_LE(most, 2.0L);
        std::printf("[ measured ] the largest Hermite weight's distance from Keys': %.4Lf of 2^-30\n", most);
    }


    // @relation(CAT-DELAY-LINE-025, CAT-DELAY-LINE-026, scope=function)
    TYPED_TEST(delay_line_fixed, EachReadAndFadeIsTheModelBitForBit) {
        using format = TypeParam;
        // At rest at the least and the longest time of a line every call wraps; fades of 1, 7 and
        // 200 frames; one set while a fade runs and one while three run; one of 0 frames.
        const std::vector<std::vector<step>> runs{
            {{0, 1, 0.37, 64}},
            {{0, 40, 0.9, 64}},
            {{0, 3, 0.25, 7}, {50, 9, 0.5, 7}, {120, 9, 0.75, 1}, {200, 30, 0.1, 200}},
            {{0, 5, 0.0, 200}, {100, 20, 0.6, 200}, {180, 33, 0.3, 90}, {200, 12, 0.8, 50}, {260, 2, 0.45, 0}},
            {{0, 10, 0.123, 48}, {10, 11, 0.987, 48}, {20, 12, 0.5, 48}, {30, 13, 0.0, 0}, {600, 13, 0.0, 9}},
        };
        std::uint32_t seed = 1u;
        for (const auto& steps : runs) {
            EXPECT_TRUE((is_the_model<delay_line<format, 1>>(steps, 40, 900, ++seed)));
            EXPECT_TRUE((is_the_model<delay_line<format, 2>>(steps, 40, 900, ++seed)));
            EXPECT_TRUE((is_the_model<delay_line<format, 3, delay_read::linear>>(steps, 40, 900, ++seed)));
            std::vector<step> whole = steps;
            for (step& s : whole) {
                s.fraction = 0.0;
            }
            EXPECT_TRUE((is_the_model<delay_line<format, 2, delay_read::truncated>>(whole, 40, 900, ++seed)));
        }
    }


    // @relation(CAT-DELAY-LINE-025, CAT-DELAY-LINE-026, scope=function)
    TYPED_TEST(delay_line_fixed, AConstantPassesEveryReadAndFadeUnchanged) {
        using format = TypeParam;
        using word   = storage_t<format>;
        const std::vector<step> steps{{0, 3, 0.37, 30}, {80, 9, 0.5, 30}, {95, 20, 0.81, 40}, {200, 2, 0.0, 0}};
        for (const word v :
             {std::numeric_limits<word>::max(), std::numeric_limits<word>::min(), word{0}, word{12345}, word{-1}}) {
            std::vector<word> in(2 * 300, v);
            auto              out = run_line<delay_line<format, 2>>(steps, 40, in, calls_of_37);
            out.erase(out.begin(), out.begin() + (2 * 25)); // the line's silence before the input
            EXPECT_TRUE(same_bits(out, std::vector<word>(out.size(), v))) << v;
        }
    }


    // @relation(CAT-DELAY-LINE-003, CAT-DELAY-LINE-025, scope=function)
    TYPED_TEST(delay_line_fixed, ATruncatedReadAndHermiteAtZeroAreTheFixedDelay) {
        using format            = TypeParam;
        using word              = storage_t<format>;
        const auto        in    = words<format>(2 * 2000, 9u, 0.0);
        const auto        fixed = catenae::chain(catenae::delay<format, 2, 100>{});
        auto              m     = std::make_unique<catenae::memory_of<decltype(fixed)>>();
        std::vector<word> want(in.size());
        fixed.reset(*m);
        static_cast<void>(fixed.process(*m, catenae::span<const word>(in), catenae::span<word>(want)));
        const std::vector<step> steps{{0, 100, 0.0, 64}};
        EXPECT_TRUE(
            same_bits(run_line<delay_line<format, 2, delay_read::truncated>>(steps, 400, in, random_calls{}), want));
        EXPECT_TRUE(same_bits(run_line<delay_line<format, 2>>(steps, 400, in, random_calls{}), want));
        EXPECT_TRUE(
            same_bits(run_line<delay_line<format, 2, delay_read::linear>>(steps, 400, in, random_calls{}), want));
    }


    // @relation(CAT-DELAY-LINE-009, scope=function)
    TYPED_TEST(delay_line_fixed, ItsOutputIsTheSameUnderAnySplit) {
        using format = TypeParam;
        const std::vector<step> steps{{0, 4, 0.3, 50}, {70, 30, 0.7, 50}, {90, 8, 0.2, 25}, {300, 8, 0.2, 25}};
        const auto              in = words<format>(2 * 800, 4u, 0.0);
        const auto once = run_line<delay_line<format, 2>>(steps, 40, in, [](std::size_t) { return std::size_t{800}; });
        EXPECT_TRUE(same_bits(run_line<delay_line<format, 2>>(steps, 40, in, random_calls{}), once));
        EXPECT_TRUE(same_bits(run_line<delay_line<format, 2>>(steps, 40, in, calls_of_37), once));
    }


    // @relation(CAT-DELAY-LINE-011, CAT-DELAY-LINE-024, scope=function)
    TEST(delay_line_fixed_design, TheDeviationIsDoublesWithinItsResolution) {
        long double most = 0.0L;
        for (const double f : {0.0, 0.01, 0.1, 0.25, 0.37, 0.5, 0.63, 0.75, 0.9, 0.999}) {
            const std::uint32_t q  = word_of(f);
            const double        fd = std::ldexp(static_cast<double>(q), -32);
            const auto          h  = *catenae::delay_line_design<q31, delay_read::hermite>::from_spec({1, q, 4, 0});
            const auto          l  = *catenae::delay_line_design<q15, delay_read::linear>::from_spec({1, q, 4, 0});
            const auto          hd = *catenae::delay_line_design<double, delay_read::hermite>::from_spec({1, fd, 4, 0});
            const auto          ld = *catenae::delay_line_design<double, delay_read::linear>::from_spec({1, fd, 4, 0});
            most                   = std::max(most, std::fabs(std::ldexp(static_cast<long double>(h.deviation()), -32)
                                                              - static_cast<long double>(hd.deviation())));
            most                   = std::max(most, std::fabs(std::ldexp(static_cast<long double>(l.deviation()), -32)
                                                              - static_cast<long double>(ld.deviation())));
            const auto stage       = delay_line<q31, 1>(h);
            EXPECT_NEAR(stage.latency().deviation, static_cast<float>(hd.deviation()), 1.0e-6f) << f;
        }
        EXPECT_LE(most, std::ldexp(1.0L, -24));
        std::printf("[ measured ] the fixed-point deviation's largest distance from double's: %.3Le frames\n", most);
    }


    /// The largest error in last bits of `Line` over `in` against the same delay in double, with
    /// `steps`, where the double read is inside the word.
    template <typename Line>
    double error_over(const std::vector<step>&                                      steps,
                      const std::vector<storage_t<typename line_of<Line>::format>>& in) {
        using format             = typename line_of<Line>::format;
        constexpr std::size_t ch = Line::input_port::channels;
        using twin               = delay_line<double, ch, read_of<Line>>;
        std::vector<double> din(in.size());
        for (std::size_t i = 0; i < in.size(); ++i) {
            din[i] = static_cast<double>(in[i]) / whole<format>;
        }
        const auto   got  = run_line<Line>(steps, 40, in, calls_of_37);
        const auto   want = run_line<twin>(steps, 40, din, calls_of_37);
        const double top  = static_cast<double>(std::numeric_limits<storage_t<format>>::max());
        double       most = 0.0;
        for (std::size_t i = 0; i < got.size(); ++i) {
            const double w = want[i] * whole<format>;
            if (w <= top && w >= -top - 1.0) {
                most = std::max(most, std::fabs(static_cast<double>(got[i]) - w));
            }
        }
        return most;
    }

    /// The same over 3000 frames of noise to `amplitude`.
    template <typename Line>
    double floor_of(const std::vector<step>& steps, double amplitude, std::uint32_t seed) {
        return error_over<Line>(
            steps, words<typename line_of<Line>::format>(Line::input_port::channels * 3000, seed, amplitude));
    }

    /// The steps with each fraction a Q0.32 word, so `double`'s design reads the same fraction.
    std::vector<step> in_words(std::vector<step> steps) {
        for (step& s : steps) {
            s.fraction = std::ldexp(static_cast<double>(word_of(s.fraction)), -32);
        }
        return steps;
    }

    /// The bound the card states at rest, in last bits: the one rounding's half, and the weights'
    /// distances from Keys' values, 4 of Q1.30's last bits summed, times the input's peak.
    template <typename S>
    constexpr double stated_at_rest = std::is_same<S, q15>::value   ? 0.5002
                                      : std::is_same<S, q31>::value ? 8.5
                                                                    : 1.0;

    /// The bound through a fade: a gain under k / L by less than 2^-32 besides, twice in three reads.
    template <typename S>
    constexpr double stated_in_a_fade = std::is_same<S, q15>::value   ? 0.5002
                                        : std::is_same<S, q31>::value ? 11.0
                                                                      : 1.2;


    // @relation(CAT-DELAY-LINE-027, scope=function)
    TYPED_TEST(delay_line_fixed, ItsFloorAgainstDoubleIsStated) {
        using format         = TypeParam;
        double        rest   = 0.0;
        double        fading = 0.0;
        std::uint32_t seed   = 20u;
        for (const double f : {0.013, 0.25, 0.37, 0.5, 0.71, 0.9, 0.9999}) {
            const auto steps = in_words({{0, 6, f, 0}});
            rest             = std::max(rest, floor_of<delay_line<format, 1>>(steps, 0.89, ++seed));
            rest             = std::max(rest, floor_of<delay_line<format, 2, delay_read::linear>>(steps, 0.89, ++seed));
        }
        // Fades in two and three reads.
        const auto fades = in_words({{0, 6, 0.37, 1000}, {400, 20, 0.81, 1000}, {900, 3, 0.5, 700}, {2900, 3, 0.5, 0}});
        fading           = std::max(fading, floor_of<delay_line<format, 2>>(fades, 0.89, ++seed));
        fading           = std::max(fading, floor_of<delay_line<format, 1, delay_read::linear>>(fades, 0.89, ++seed));
        EXPECT_LE(rest, stated_at_rest<format>);
        EXPECT_LE(fading, stated_in_a_fade<format>);
        std::printf("[ measured ] the floor against double in noise: %.3f of the last bit at rest, %.3f in fades\n",
                    rest, fading);
    }


    /// The four frames a Hermite read takes, oldest first, for its output at frame `at`.
    template <typename S>
    void place(std::vector<storage_t<S>>& in, std::size_t at, std::size_t frames,
               const std::array<std::int32_t, 4>& x) {
        for (std::size_t j = 0; j < 4u; ++j) {
            in[(at - frames - 2u) + j] = static_cast<storage_t<S>>(x[j]);
        }
    }

    /// The fraction, over 2^32, at which Hermite's four weights are furthest from Keys' values, 3.9963
    /// of Q1.30's last bits summed: `docs/sketches/delay_line_fixed/every_fraction.cpp` tries all 2^32.
    constexpr std::uint32_t furthest = 2092540u;

    /// Four frames for a read there, signed as the weights differ from Keys' and rounded the same
    /// way, found by search: q15's two outer ones differ so that its read stands at a half.
    template <typename S>
    constexpr std::array<std::int32_t, 4> worst = {134203730, 134216695, -134217722, 134217726};
    template <>
    constexpr std::array<std::int32_t, 4> worst<q15> = {-32193, -32768, 32761, -30874};
    template <>
    constexpr std::array<std::int32_t, 4> worst<q31> = {2147404534, 2147444657, -2147483647, 2147483617};


    // @relation(CAT-DELAY-LINE-027, scope=function)
    TYPED_TEST(delay_line_fixed, AnInputComesToTheBoundAtRest) {
        using format     = TypeParam;
        const auto error = [](const std::array<std::int32_t, 4>& x) {
            std::vector<storage_t<format>> in(8, 0);
            place<format>(in, 5u, 1u, x);
            return error_over<delay_line<format, 1>>({{0, 1, std::ldexp(static_cast<double>(furthest), -32), 0}}, in);
        };
        const double reached = error(worst<format>);
        EXPECT_LE(reached, stated_at_rest<format>);
        EXPECT_GE(reached, (std::is_same<format, q15>::value ? 0.50012 : 0.999 * stated_at_rest<format>));
        std::printf("[ measured ] an input at rest reads %.6f of the last bit from double\n", reached);
        if constexpr (std::is_same<format, q4_27>::value) { // past 1.0 its words, and so its errors, are q31's
            const double past = error(worst<q31>);
            EXPECT_LE(past, stated_at_rest<q31>);
            EXPECT_GE(past, 0.999 * stated_at_rest<q31>);
        }
    }


    // @relation(CAT-DELAY-LINE-027, scope=function)
    TYPED_TEST(delay_line_fixed, AFadesGainAddsToTheWeightsErrors) {
        using format = TypeParam;
        // 255 divides 2^32 - 1, so the gain at frame 254 of a fade of 255 is under 254 / 255 by
        // 254 / 255 of 2^-32, and 641 divides 2^32 + 1, so the gain at a fade of 641's first frame is
        // under 1 / 641 by 640 / 641 of it. Each leaves the output nearer the read faded from: here
        // Hermite's overshoot at a half, 1.25, on the side to which the read at `furthest` is off.
        const double            f        = std::ldexp(static_cast<double>(furthest), -32);
        constexpr std::size_t   at       = 40u + 254u;
        const std::vector<step> two      = {{0, 10, 0.5, 255}, {41, 2, f, 255}};
        const std::vector<step> three    = {{0, 10, 0.5, 255}, {40, 2, f, 255}, {at, 20, 0.5, 641}};
        const std::int32_t      sign     = worst<format>[0] < 0 ? -1 : 1;
        double                  in_two   = 0.0;
        double                  in_three = 0.0;
        for (std::int32_t d = 0; d < 100; ++d) { // the reads faded from a little less each time: another rounding
            const std::int32_t             y = sign * (std::abs(worst<format>[2]) - (d * 3));
            std::vector<storage_t<format>> in(at + 1u, 0);
            place<format>(in, at, 2u, worst<format>);
            place<format>(in, at, 10u, {-y, y, y, -y});
            place<format>(in, at, 20u, {y, -y, -y, y});
            in_two   = std::max(in_two, error_over<delay_line<format, 1>>(two, in));
            in_three = std::max(in_three, error_over<delay_line<format, 1>>(three, in));
        }
        EXPECT_LE(in_two, stated_in_a_fade<format>);
        EXPECT_LE(in_three, stated_in_a_fade<format>);
        if constexpr (!std::is_same<format, q15>::value) { // q15's gain adds under 2^-15 of its last bit
            EXPECT_GE(in_two, 1.05 * stated_at_rest<format>);
            EXPECT_GE(in_three, in_two);
        }
        std::printf(
            "[ measured ] an input in a fade reads %.6f of the last bit from double in two reads, %.6f in three\n",
            in_two, in_three);
    }


    /// The format's whole, 1.0: Q4.27's one, and q15's and q31's largest word.
    template <typename S>
    constexpr storage_t<S> whole_of() noexcept {
        if constexpr (std::is_same<S, q4_27>::value) {
            return std::int32_t{1} << 27;
        }
        else {
            return std::numeric_limits<storage_t<S>>::max();
        }
    }


    // @relation(CAT-DELAY-LINE-028, scope=function)
    TYPED_TEST(delay_line_fixed, HermitesOvershootSaturatesInQ15AndQ31) {
        using format = TypeParam;
        using word   = storage_t<format>;
        // -1, 1, 1, -1 of the format's whole, oldest first, read at a half: 1.25.
        const word        hi = whole_of<format>();
        const word        lo = static_cast<word>(-hi);
        std::vector<word> in{lo, hi, hi, lo, hi, lo, lo, hi, 0, 0, 0, 0};
        const auto        out = run_line<delay_line<format, 1>>({{0, 1, 0.5, 0}}, 4, in, calls_of_37);
        // A time of 1 frame reads frames n - 3 to n: frame 3 reads -1, 1, 1, -1 and frame 7 the negation.
        if constexpr (std::is_same<format, q4_27>::value) {
            EXPECT_EQ(out[3], 5 * (std::int32_t{1} << 25)); // 1.25: Q4.27 has the headroom
            EXPECT_EQ(out[7], -5 * (std::int32_t{1} << 25));
        }
        else {
            EXPECT_EQ(out[3], std::numeric_limits<word>::max());
            EXPECT_EQ(out[7], std::numeric_limits<word>::min());
        }
    }


    /// The four checks every stage meets.
    template <typename Stage>
    void every_check_passes(const Stage& stage) {
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 1000));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage, 2000));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true, 64));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage, 1500));
    }


    // @relation(CAT-STAGE-026, scope=function)
    TEST(delay_line_fixed_harness, EveryCheckPasses) {
        every_check_passes(*delay_line<q15, 2>::from_spec({7, 0x5EB851EBu, 40, 16}));
        every_check_passes(*delay_line<q31, 1, delay_read::linear>::from_spec({0, 0x40000000u, 9, 4}));
        every_check_passes(*delay_line<q4_27, 2>::from_spec({3, 0x80000000u, 3, 0}));
        every_check_passes(*delay_line<q31, 1, delay_read::truncated>::from_spec({33, 0u, 33, 0}));
        every_check_passes(catenae::gain<q31, 2>(std::int32_t{1} << 26, 0)
                           | *delay_line<q31, 2>::from_spec({7, 0x5EB851EBu, 40, 16}));
    }

} // namespace
