/// @file test_delay_line.cpp
/// @brief The delay line: its designer, its line, each read against its definition, the fade, a
/// design set while one runs, its latency and tail, and the generic harness over it and its
/// holders (include/catenae/delay_line.h).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/delay.h"
#include "catenae/delay_line.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/parallel.h"
#include "catenae/steady.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "delay_line_support.h"

namespace {

    using catenae::delay_line;
    using catenae::delay_line_design;
    using catenae::delay_line_spec;
    using catenae::delay_read;
    using delay_line_support::modelled;
    using delay_line_support::noise;
    using delay_line_support::same_bits;
    using delay_line_support::step;
    using delay_line_support::through;

    struct slap {};

    /// Calls of 37 frames.
    constexpr auto calls_of_37 = [](std::size_t) { return std::size_t{37}; };

    /// Calls of 0 to 80 frames, from a sequence of their own.
    struct random_calls {
        std::uint32_t seed = 3u;

        std::size_t operator()(std::size_t) {
            seed = (seed * 1664525u) + 1013904223u;
            return (seed >> 8) % 81u;
        }
    };

    /// Whether two values are the same bits.
    template <typename S>
    bool same(S a, S b) {
        return std::memcmp(&a, &b, sizeof(S)) == 0;
    }

    /// The steps with each fraction rounded to `S`, as the stage holds it.
    template <typename S>
    std::vector<step> in_format(std::vector<step> steps) {
        for (step& s : steps) {
            s.fraction = static_cast<double>(static_cast<S>(s.fraction));
        }
        return steps;
    }

    /// The largest difference from the model of the delay line `Line` over `steps`, called in
    /// pieces of 37 frames, through a chain of its own.
    template <typename Line>
    long double from_model(const std::vector<step>& steps0, std::uint32_t longest, std::size_t frames,
                           std::uint32_t seed) {
        using sample                = typename Line::input_port::value_type;
        constexpr std::size_t ch    = Line::input_port::channels;
        const auto            steps = in_format<sample>(steps0);
        const auto            in    = noise<sample>(frames * ch, seed);
        const auto            first = delay_line_support::design_of<typename Line::design_type>(steps[0], longest);
        const auto            got   = through<Line>(catenae::chain(Line(first)), steps, longest, in, calls_of_37);
        const delay_read      read  = std::is_same<typename Line::design_type::read_type,
                                                   catenae::delay_line_read<sample, delay_read::truncated>>::value
                                          ? delay_read::truncated
                                      : std::is_same<typename Line::design_type::read_type,
                                                     catenae::delay_line_read<sample, delay_read::linear>>::value
                                          ? delay_read::linear
                                          : delay_read::hermite;
        return delay_line_support::largest_difference(got, modelled(read, ch, steps, in));
    }

    /// The model's bound: a few of the format's last bits on values near 0.5.
    template <typename S>
    constexpr long double bound = std::is_same<S, float>::value ? 6.0e-7L : 2.0e-15L;


    template <typename S>
    class delay_line_typed : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(delay_line_typed, formats, );


    // @relation(CAT-DELAY-LINE-001, scope=function)
    TEST(delay_line_design, FromSpecRefusesEachSpecItCannotMake) {
        using hermite   = delay_line_design<float, delay_read::hermite>;
        using linear    = delay_line_design<float, delay_read::linear>;
        using truncated = delay_line_design<float, delay_read::truncated>;
        const auto spec =
            delay_line_spec<float>{}.with_frames(10).with_fraction(0.25f).with_longest_frames(100).with_fade_frames(64);
        EXPECT_TRUE(hermite::from_spec(spec).has_value());
        EXPECT_TRUE(linear::from_spec(spec).has_value());
        // A fraction outside [0, 1), not a number, or other than 0 for a truncated read.
        for (const float f : {-0.25f, 1.0f, 1.5f, std::nanf("")}) {
            EXPECT_EQ(hermite::from_spec(spec.with_fraction(f)).error(), catenae::status::invalid_argument) << f;
        }
        EXPECT_EQ(truncated::from_spec(spec).error(), catenae::status::invalid_argument);
        EXPECT_TRUE(truncated::from_spec(spec.with_fraction(0.0f)).has_value());
        EXPECT_TRUE(truncated::from_spec(spec.with_fraction(-0.0f)).has_value());
        // A time past the longest, or below the read's least.
        EXPECT_EQ(hermite::from_spec(spec.with_frames(101)).error(), catenae::status::out_of_range);
        EXPECT_TRUE(hermite::from_spec(spec.with_frames(100)).has_value());
        EXPECT_EQ(hermite::from_spec(spec.with_frames(0)).error(), catenae::status::out_of_range);
        EXPECT_TRUE(linear::from_spec(spec.with_frames(0)).has_value());
        EXPECT_TRUE(truncated::from_spec(spec.with_frames(0).with_fraction(0.0f)).has_value());
        // A longest past 2^32 - 1 less the reach.
        const auto far = spec.with_longest_frames(0xFFFFFFFFu - 3u);
        EXPECT_TRUE(hermite::from_spec(far).has_value());
        EXPECT_EQ(hermite::from_spec(far.with_longest_frames(0xFFFFFFFFu - 2u)).error(), catenae::status::out_of_range);
        EXPECT_TRUE(linear::from_spec(spec.with_longest_frames(0xFFFFFFFFu - 2u)).has_value());
        EXPECT_EQ(linear::from_spec(spec.with_longest_frames(0xFFFFFFFFu - 1u)).error(), catenae::status::out_of_range);
        // The stage's own, and a design in a constant expression.
        EXPECT_EQ((delay_line<float, 2>::from_spec(spec.with_frames(0)).error()), catenae::status::out_of_range);
        constexpr auto made = delay_line<double, 1, delay_read::linear>::from_spec({7, 0.5, 9, 3});
        static_assert(made.has_value() && made->design().longest_frames() == 9u && made->design().fade_frames() == 3u,
                      "a constant delay");
        EXPECT_EQ(made->design().spec().frames, 7u);
    }


    // @relation(CAT-DELAY-LINE-004, scope=function)
    // @relation(CAT-DELAY-LINE-005, scope=function)
    TYPED_TEST(delay_line_typed, TheWeightsAreEachReadsDefinition) {
        using sample      = TypeParam;
        const double each = std::is_same<sample, float>::value ? 4.0e-7 : 2.0e-15;
        for (int i = 0; i < 1000; ++i) {
            const sample f   = static_cast<sample>(i) / sample(1000);
            const double lf  = static_cast<double>(f);
            const auto   lin = delay_line_design<sample, delay_read::linear>::from_spec({4, f, 8, 0})->read().weights;
            EXPECT_NEAR(static_cast<double>(lin[0]), lf, each);
            EXPECT_NEAR(static_cast<double>(lin[1]), 1.0 - lf, each);
            // Hermite's, oldest frame first, are Keys' kernel at the frames d + 2 to d - 1 back.
            const auto her = delay_line_design<sample, delay_read::hermite>::from_spec({4, f, 8, 0})->read().weights;
            for (std::size_t j = 0; j < 4; ++j) {
                const long double back = 6.0L - static_cast<long double>(j); // d + 2, d + 1, d, d - 1
                const long double want = delay_line_support::keys((back - 4.0L) - static_cast<long double>(f));
                EXPECT_NEAR(static_cast<double>(her[j]), static_cast<double>(want), each) << i << " " << j;
            }
        }
        const auto one =
            delay_line_design<sample, delay_read::truncated>::from_spec({4, sample(0), 8, 0})->read().weights;
        EXPECT_TRUE(same(one[0], sample(1)));
    }


    // @relation(CAT-DELAY-LINE-002, scope=function)
    TEST(delay_line, TheBackingIsTheLongestAndTheReachInFrames) {
        EXPECT_EQ((delay_line<float, 2, delay_read::truncated>::from_spec({0, 0.0f, 1000, 0})->backing_size()), 2002u);
        EXPECT_EQ((delay_line<float, 2, delay_read::linear>::from_spec({0, 0.0f, 1000, 0})->backing_size()), 2004u);
        EXPECT_EQ((delay_line<float, 2>::from_spec({1, 0.0f, 1000, 0})->backing_size()), 2006u);
        EXPECT_EQ((delay_line<double, 1>::from_spec({1, 0.0, 96000, 0})->backing_size()), 96003u);
        const auto      longest = delay_line<float, 2>::from_spec({1, 0.0f, 0xFFFFFFFFu - 3u, 0});
        const long long frames  = 0xFFFFFFFFll;
        if (sizeof(std::size_t) == 4) {
            // On a 32-bit target the product wraps, so the size is SIZE_MAX, which the chain's
            // boundary check refuses: no memory holds it.
            EXPECT_EQ(longest->backing_size(), SIZE_MAX);
            const auto         c = catenae::chain(*longest);
            auto               m = std::make_unique<catenae::memory_of<decltype(c)>>();
            std::vector<float> line(16);
            CATENAE_EXPECT_CHECK(catenae::check::backing_length,
                                 c.reset(*m, catenae::backing<delay_line<float, 2>>(line)));
        }
        else {
            EXPECT_EQ(static_cast<long long>(longest->backing_size()), frames * 2);
        }
    }


    // @relation(CAT-DELAY-LINE-002, scope=function)
    // @relation(CAT-DELAY-LINE-006, scope=function)
    TYPED_TEST(delay_line_typed, AResetEmptiesTheLineAndRestsAtTheDesignsTime) {
        using sample = TypeParam;
        using line   = delay_line<sample, 2, delay_read::linear>;
        // The backing holds 99s; the frames before the input reaches the read are 0.
        const std::vector<step> steps{{0, 30, 0.5, 64}};
        std::vector<sample>     in(2 * 100, sample(0));
        in[0]          = sample(1);
        in[1]          = sample(-1);
        const auto c   = catenae::chain(line(delay_line_support::design_of<typename line::design_type>(steps[0], 40)));
        const auto out = through<line>(c, steps, 40, in, calls_of_37);
        for (std::size_t f = 0; f < 100; ++f) {
            const bool read = f == 30 || f == 31;
            EXPECT_TRUE(same(out[f * 2], read ? sample(0.5) : sample(0))) << f;
            EXPECT_TRUE(same(out[(f * 2) + 1], read ? sample(-0.5) : sample(0))) << f;
        }
    }


    // @relation(CAT-DELAY-LINE-003, scope=function)
    TEST(delay_line, ATruncatedReadIsTheFixedDelayBitForBit) {
        using line               = delay_line<float, 2, delay_read::truncated>;
        const auto         in    = noise<float>(2 * 5800, 7u);
        const auto         fixed = catenae::chain(catenae::delay<float, 2, 100>{});
        auto               m     = std::make_unique<catenae::memory_of<decltype(fixed)>>();
        std::vector<float> want(in.size());
        fixed.reset(*m);
        for (std::size_t at = 0; at < 5800; at += 29) {
            static_cast<void>(fixed.process(*m, catenae::span<const float>(in.data() + (at * 2), 58),
                                            catenae::span<float>(want.data() + (at * 2), 58)));
        }
        const std::vector<step> steps{{0, 100, 0.0, 64}};
        const auto              c = catenae::chain(line(*line::design_type::from_spec({100, 0.0f, 400, 64})));
        EXPECT_TRUE(same_bits(through<line>(c, steps, 400, in, random_calls{}), want));
    }


    // @relation(CAT-DELAY-LINE-003, scope=function)
    // @relation(CAT-DELAY-LINE-004, scope=function)
    // @relation(CAT-DELAY-LINE-005, scope=function)
    // @relation(CAT-DELAY-LINE-006, scope=function)
    TYPED_TEST(delay_line_typed, EachReadIsItsDefinitionAtRest) {
        using sample = TypeParam;
        // A line of 40 frames, which every call wraps, at times from the least to the longest.
        for (const std::uint32_t d : {1u, 2u, 17u, 39u, 40u}) {
            for (const double f : {0.0, 0.37, 0.5, 0.9}) {
                const std::vector<step> s{{0, d, f, 64}};
                EXPECT_LE((from_model<delay_line<sample, 2>>(s, 40, 600, d)), bound<sample>) << d << " " << f;
                EXPECT_LE((from_model<delay_line<sample, 1, delay_read::linear>>(s, 40, 600, d)), bound<sample>)
                    << d << " " << f;
                EXPECT_LE((from_model<delay_line<sample, 3, delay_read::linear>>(s, 40, 600, d)), bound<sample>)
                    << d << " " << f;
            }
            const std::vector<step> t{{0, d, 0.0, 64}};
            EXPECT_LE((from_model<delay_line<sample, 2, delay_read::truncated>>(t, 40, 600, d)), 0.0L) << d;
        }
        // The least time of a truncated and a linear read is 0: the frame just written.
        const std::vector<step> zero{{0, 0, 0.0, 64}};
        EXPECT_LE((from_model<delay_line<sample, 1, delay_read::truncated>>(zero, 5, 100, 1u)), 0.0L);
        const std::vector<step> zero_half{{0, 0, 0.5, 64}};
        EXPECT_LE((from_model<delay_line<sample, 2, delay_read::linear>>(zero_half, 5, 100, 2u)), bound<sample>);
    }


    // @relation(CAT-DELAY-LINE-007, scope=function)
    TYPED_TEST(delay_line_typed, AFadeIsTheLinearLawAndEndsOnItsNewRead) {
        using sample = TypeParam;
        using line   = delay_line<sample, 1, delay_read::truncated>;
        // A ramp, so each read is a distinct copy and each frame's gain can be computed alone.
        std::vector<sample> in(400);
        for (std::size_t i = 0; i < in.size(); ++i) {
            in[i] = sample(1) + (static_cast<sample>(i) * sample(0.001));
        }
        const std::uint32_t     fade = 100;
        const std::vector<step> steps{{0, 10, 0.0, fade}, {150, 60, 0.0, fade}};
        const auto              first = *line::design_type::from_spec({10, sample(0), 80, fade});
        const sample            inv   = first.inverse_fade();
        EXPECT_TRUE(same(inv, sample(1) / sample(100)));
        for (const bool random : {false, true}) {
            const auto out = random ? through<line>(catenae::chain(line(first)), steps, 80, in, random_calls{})
                                    : through<line>(catenae::chain(line(first)), steps, 80, in, calls_of_37);
            for (std::size_t n = 150; n < 400; ++n) {
                const sample      a    = in[n - 10];
                const sample      b    = in[n - 60];
                const std::size_t k    = n - 149; // frames of the fade written, this one included
                sample            want = b;
                if (k < fade) {
                    const sample g = static_cast<sample>(k) * inv;
                    want           = a + (g * (b - a));
                }
                EXPECT_TRUE(same(out[n], want)) << n;
            }
        }
        // A fade of 0 frames jumps at the next call.
        const std::vector<step> jump{{0, 10, 0.0, 0}, {150, 60, 0.0, 0}};
        const auto out = through<line>(catenae::chain(line(*line::design_type::from_spec({10, sample(0), 80, 0}))),
                                       jump, 80, in, calls_of_37);
        EXPECT_TRUE(same(out[149], in[139]));
        EXPECT_TRUE(same(out[150], in[90]));
    }


    // @relation(CAT-DELAY-LINE-007, scope=function)
    // @relation(CAT-DELAY-LINE-008, scope=function)
    // @relation(CAT-DELAY-LINE-009, scope=function)
    TEST(delay_line, AConstantPassesAFadeUnchanged) {
        using line = delay_line<float, 2, delay_read::truncated>;
        // A design every 7 calls of 64, so fades of 1001 frames meet a third read and one waits.
        std::vector<step>   steps{{0, 100, 0.0, 0}};
        const std::uint32_t times[] = {37, 399, 5, 250, 0, 123};
        for (std::size_t call = 14; call < 600; call += 7) {
            steps.push_back({call * 64, times[(call / 7) % 6], 0.0, 1001});
        }
        const std::vector<float> in(2 * 64 * 600, 0.3f);
        const auto               c   = catenae::chain(line(*line::design_type::from_spec({100, 0.0f, 400, 0})));
        const auto               out = through<line>(c, steps, 400, in, [](std::size_t) { return std::size_t{64}; });
        std::size_t              off = 0;
        for (std::size_t i = 2 * 64 * 8; i < out.size(); ++i) {
            off += same(out[i], 0.3f) ? 0u : 1u;
        }
        EXPECT_EQ(off, 0u);
    }


    // @relation(CAT-DELAY-LINE-007, scope=function)
    // @relation(CAT-DELAY-LINE-008, scope=function)
    // @relation(CAT-DELAY-LINE-009, scope=function)
    TYPED_TEST(delay_line_typed, EachFadeIsItsDefinition) {
        using sample = TypeParam;
        // One fade; a third read mid-fade; a fourth design that waits for the third fade to end;
        // a fade of 0 between them.
        const std::vector<step> one{{0, 100, 0.37, 256}, {1110, 130, 0.8, 256}};
        const std::vector<step> third{{0, 100, 0.37, 256}, {1110, 130, 0.8, 256}, {1221, 7, 0.25, 300}};
        const std::vector<step> waits{
            {0, 100, 0.37, 256}, {1110, 130, 0.8, 512}, {1221, 7, 0.25, 512}, {1332, 390, 0.5, 100}};
        const std::vector<step> jumps{{0, 100, 0.37, 0}, {1110, 130, 0.8, 0}, {1300, 12, 0.5, 90}, {1330, 50, 0.1, 0}};
        for (const auto& s : {one, third, waits, jumps}) {
            EXPECT_LE((from_model<delay_line<sample, 2>>(s, 400, 3000, 11u)), bound<sample>);
            EXPECT_LE((from_model<delay_line<sample, 2, delay_read::linear>>(s, 400, 3000, 12u)), bound<sample>);
        }
        const std::vector<step> truncated{{0, 100, 0.0, 256}, {1110, 0, 0.0, 256}, {1221, 399, 0.0, 64}};
        EXPECT_LE((from_model<delay_line<sample, 2, delay_read::truncated>>(truncated, 400, 3000, 13u)), bound<sample>);
    }


    // @relation(CAT-DELAY-LINE-009, scope=function)
    TYPED_TEST(delay_line_typed, ItsOutputIsTheSameUnderAnySplitAndChunk) {
        using sample = TypeParam;
        using line   = delay_line<sample, 2>;
        const std::vector<step> steps{{0, 100, 0.37, 256},
                                      {1110, 130, 0.8, 512},
                                      {1221, 7, 0.25, 512},
                                      {1332, 390, 0.5, 100},
                                      {2220, 12, 0.5, 333}};
        const auto              in    = noise<sample>(2 * 6000, 21u);
        const auto              first = delay_line_support::design_of<typename line::design_type>(steps[0], 400);
        const auto              want  = through<line>(catenae::chain(line(first)), steps, 400, in, calls_of_37);
        EXPECT_TRUE(same_bits(through<line>(catenae::chain(line(first)), steps, 400, in, random_calls{}), want));
        EXPECT_TRUE(
            same_bits(through<line>(catenae::with_chunk<16>(line(first)), steps, 400, in, random_calls{7u}), want));
    }


    // @relation(CAT-DELAY-LINE-010, scope=function)
    TEST(delay_line, ADesignWhoseTimeIsFadingInStartsNothing) {
        using line                 = delay_line<float, 2>;
        const auto              in = noise<float>(2 * 2000, 5u);
        const std::vector<step> plain{{0, 100, 0.37, 0}, {300, 130, 0.8, 256}};
        // The same time, set again mid-fade with another length: the running fade goes on.
        const std::vector<step> again{{0, 100, 0.37, 0}, {300, 130, 0.8, 256}, {400, 130, 0.8, 900}};
        const auto              first = *line::design_type::from_spec({100, 0.37f, 400, 0});
        EXPECT_TRUE(same_bits(through<line>(catenae::chain(line(first)), again, 400, in, calls_of_37),
                              through<line>(catenae::chain(line(first)), plain, 400, in, calls_of_37)));
        // And at rest, a design whose time is the read's starts nothing either.
        const std::vector<step> rest{{0, 100, 0.37, 0}, {300, 100, 0.37, 256}};
        const std::vector<step> none{{0, 100, 0.37, 0}};
        EXPECT_TRUE(same_bits(through<line>(catenae::chain(line(first)), rest, 400, in, calls_of_37),
                              through<line>(catenae::chain(line(first)), none, 400, in, calls_of_37)));
    }


    // @relation(CAT-DELAY-LINE-011, scope=function)
    TEST(delay_line, ItsLatencyIsTheDesignsTimeWithItsDeviation) {
        static_assert(!catenae::stage_traits<delay_line<float, 2>>::has_exact_latency, "the design's");
        const auto lat = delay_line<float, 2>::from_spec({4800, 0.37f, 9600, 0})->latency();
        EXPECT_FLOAT_EQ(lat.nominal, 4800.37f);
        EXPECT_NEAR(lat.deviation, 0.1135f, 5e-5f);
        // The deviation at each fraction, the same for both reads, 0 at 0 and a half.
        const double fractions[] = {0.0, 0.1, 0.25, 0.37, 0.5, 0.75, 0.9};
        const double deviation[] = {0.0, 0.0878, 0.1500, 0.1135, 0.0, 0.1500, 0.0878};
        for (std::size_t i = 0; i < 7; ++i) {
            const auto h = delay_line_design<double, delay_read::hermite>::from_spec({10, fractions[i], 20, 0});
            const auto l = delay_line_design<double, delay_read::linear>::from_spec({10, fractions[i], 20, 0});
            EXPECT_NEAR(h->deviation(), deviation[i], 5e-5) << fractions[i];
            EXPECT_NEAR(l->deviation(), deviation[i], 5e-5) << fractions[i];
            const auto f =
                delay_line_design<float, delay_read::hermite>::from_spec({10, static_cast<float>(fractions[i]), 20, 0});
            EXPECT_NEAR(f->deviation(), static_cast<float>(deviation[i]), 1e-4f) << fractions[i];
        }
        EXPECT_FLOAT_EQ((delay_line<float, 1, delay_read::truncated>::from_spec({7, 0.0f, 9, 0})->latency().deviation),
                        0.0f);
    }


    // @relation(CAT-DELAY-LINE-012, scope=function)
    TEST(delay_line, ItsTailIsTheLineAndItsResidueNothing) {
        using line   = delay_line<float, 2>;
        const auto c = catenae::chain(*line::from_spec({990, 0.5f, 1000, 64}));
        EXPECT_EQ(c.tail_frames(), 1003u);
        EXPECT_EQ(c.practical_tail_frames(), 1003u);
        EXPECT_FLOAT_EQ(c.stage<0>().flush_residue(), 0.0f);
        EXPECT_EQ((delay_line<double, 1, delay_read::truncated>::from_spec({0, 0.0, 7, 0})->tail_frames()), 8u);
        EXPECT_EQ((delay_line<double, 1, delay_read::linear>::from_spec({0, 0.0, 7, 0})->tail_frames()), 9u);
        // An impulse as the last frame in: the flush writes the line, its four weighted frames the
        // only ones not zero.
        auto               m = std::make_unique<catenae::memory_of<decltype(c)>>();
        std::vector<float> backing(c.backing_sizes()[0]);
        c.reset(*m, catenae::backing<line>(backing));
        std::array<float, 2> one{1.0f, 1.0f};
        std::array<float, 2> out{};
        static_cast<void>(c.process(*m, catenae::span<const float>(one), catenae::span<float>(out)));
        std::vector<float> rest(2 * 1100, 7.0f);
        ASSERT_EQ(c.flush(*m, catenae::span<float>(rest)), 1003u);
        const auto& w = c.stage<0>().design().read().weights;
        for (std::size_t f = 0; f < 1003; ++f) {
            // Frame f of the flush is f + 1 frames after the impulse; it reads 989 to 992 back.
            const float want = f >= 988 && f <= 991 ? w[991 - f] : 0.0f;
            EXPECT_TRUE(same(rest[f * 2], want)) << f;
        }
    }


    // @relation(CAT-DELAY-LINE-013, scope=function)
    TEST(delay_line, ATimePastTheBoundLineReadsAtItsLongest) {
        using line            = delay_line<float, 1, delay_read::truncated>;
        const auto         c0 = catenae::chain(*line::from_spec({100, 0.0f, 1000, 0}));
        auto               c  = c0;
        auto               m  = std::make_unique<catenae::memory_of<decltype(c)>>();
        std::vector<float> backing(c.backing_sizes()[0]);
        c.reset(*m, catenae::backing<line>(backing));
        std::vector<float> in(3000, 0.0f);
        in[0] = 1.0f;
        std::vector<float> out(in.size());
        // A design for a line of 2000 frames, at 1500: at the boundary level it reads at 1000,
        // the longest the state was bound with; the audit level refuses it.
        catenae::apply_design<line>(c, *line::design_type::from_spec({1500, 0.0f, 2000, 0}));
        if (catenae::detail::k_audit_level) {
            CATENAE_EXPECT_CHECK(
                catenae::check::backing_changed,
                static_cast<void>(c.process(*m, catenae::span<const float>(in), catenae::span<float>(out))));
            return;
        }
        static_cast<void>(c.process(*m, catenae::span<const float>(in), catenae::span<float>(out)));
        for (std::size_t n = 0; n < out.size(); ++n) {
            EXPECT_TRUE(same(out[n], n == 1000 ? 1.0f : 0.0f)) << n;
        }
    }


    // @relation(CAT-CHAIN-027, scope=function)
    // @relation(CAT-CHAIN-029, scope=function)
    TEST(delay_line, ItsBackingIsCheckedAsEveryBackingIs) {
        using line   = delay_line<float, 2>;
        const auto c = catenae::chain(*line::from_spec({10, 0.25f, 40, 16}));
        auto       m = std::make_unique<catenae::memory_of<decltype(c)>>();
        ASSERT_EQ(c.backing_sizes()[0], 86u);
        std::vector<float> backing(100);
        CATENAE_EXPECT_CHECK(catenae::check::backing_length,
                             c.reset(*m, catenae::backing<line>(catenae::span<float>(backing.data(), 85))));
        CATENAE_EXPECT_NO_CHECK(c.reset(*m, catenae::backing<line>(catenae::span<float>(backing.data(), 86))));
        // Its line over the call's output: the audit level refuses it.
        if (catenae::detail::k_audit_level) {
            std::vector<float> in(2 * 8, 0.5f);
            CATENAE_EXPECT_CHECK(catenae::check::buffers_overlap,
                                 static_cast<void>(c.process(*m, catenae::span<const float>(in),
                                                             catenae::span<float>(backing.data(), 16))));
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
    TEST(delay_line_harness, EveryCheckPasses) {
        // Each read, mono and stereo, a line every call wraps, the longest time.
        every_check_passes(*delay_line<float, 2>::from_spec({7, 0.37f, 40, 16}));
        every_check_passes(*delay_line<float, 1>::from_spec({3, 0.5f, 3, 0}));
        every_check_passes(*delay_line<double, 2, delay_read::linear>::from_spec({0, 0.25, 9, 4}));
        every_check_passes(*delay_line<float, 1, delay_read::truncated>::from_spec({33, 0.0f, 33, 0}));
        // And in four holders.
        const auto d = *delay_line<float, 2>::from_spec({7, 0.37f, 40, 16});
        every_check_passes(catenae::gain<float, 2>(0.5f, 0) | d);
        every_check_passes(catenae::steady<delay_line<float, 2>>(d));
        every_check_passes(catenae::name<slap>(d));
        every_check_passes(catenae::parallel<delay_line<float, 2>, catenae::gain<float, 1>, catenae::align::by_caller>(
            d, catenae::gain<float, 1>(0.5f, 0)));
    }

} // namespace
