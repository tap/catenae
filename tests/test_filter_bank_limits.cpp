/// @file test_filter_bank_limits.cpp
/// @brief The filter bank's limits, measured on the stage: what a step and a ramp do to a tone, how
/// long after a move a band stands at its new level, how loud the words between two unlike designs
/// are, the designs a host puts between them, silence while the words move, and a practical tail
/// against the frames it covers (requirements/filter_bank.sdoc).
//
// Copyright 2026 Timothy Place
//
// Every number is printed as it is measured, in a line that opens "[ filter bank ]", and held within
// what another maths library and another compiler may move it by. On a board a sweep keeps its first
// lines alone.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

#include <gtest/gtest.h>

#include "filter_bank_support.h"

namespace {

    using filter_bank_support::band_fit;
    using filter_bank_support::band_section;
    using filter_bank_support::between;
    using filter_bank_support::count;
    using filter_bank_support::decibels;
    using filter_bank_support::emulated;
    using filter_bank_support::filter_bank;
    using filter_bank_support::filter_bank_spec;
    using filter_bank_support::filter_of;
    using filter_bank_support::impulse_of;
    using filter_bank_support::moved_under;
    using filter_bank_support::noise_of;
    using filter_bank_support::one_band;
    using filter_bank_support::response_of;
    using filter_bank_support::rig;
    using filter_bank_support::seen;
    using filter_bank_support::shape;
    using filter_bank_support::sized;
    using filter_bank_support::table_of;
    using filter_bank_support::third_octaves;

    constexpr float octave_q = 1.41421356F; ///< an octave's
    constexpr float third_q  = 4.31847F;    ///< a third of an octave's

    // --- A design that is stepped to, and one that is ramped to ----------------------------------

    /// One band moved in one go over `length` frames under a tone at `tone`, `Sections` sections in float,
    /// printed.
    template <std::size_t Sections>
    seen one_move(const char* what, const std::vector<filter_bank_spec<float, 1>>& designs, std::uint32_t length,
                  double tone, std::size_t before) {
        const seen got = moved_under<float, Sections>(designs, length, tone, before, 9600 + length / 2);
        std::printf(
            "[ filter bank ] move: %s, %lu section(s), over %lu frames: %+.2f dB at a tone of %.0f Hz, within a "
            "hundredth of its level %lu frames on\n",
            what, count(Sections), static_cast<unsigned long>(length), got.peak, tone, count(got.settled));
        return got;
    }

    // Under a tone at the centre a step starts 20 log10(20 / 5) = 12.04 dB over the new level, less the
    // frame's own fall. The ramp takes the click first; the loudness is the memory's, and falls only as a
    // ramp grows longer than it.
    //
    // @relation(CAT-FILTER-BANK-027, CAT-FILTER-BANK-029, CAT-FILTER-BANK-030, scope=function)
    TEST(filter_bank_limits, AQThatFallsUnderATone) {
        const auto down = between<float>(1000.0, 20.0, 1000.0, 5.0, band_fit::centre);
        const auto move = [&down](std::uint32_t length) -> seen {
            return one_move<1>("Q 20 to 5 at 1 kHz", down, length, 1000.0, sized<std::size_t>(48000, 9600));
        };
        const seen step = move(0);
        EXPECT_NEAR(step.peak, 11.96, 0.03);
        EXPECT_NEAR(static_cast<double>(step.settled), 436.0, 4.0);
        EXPECT_NEAR(move(64).peak, 9.51, 0.03);
        EXPECT_NEAR(move(480).peak, 4.23, 0.03);
        const seen slow = move(4800);
        EXPECT_NEAR(slow.peak, 1.02, 0.03);
        EXPECT_NEAR(static_cast<double>(slow.settled), 4816.0, 4.0) << "a ramp is in no tail";
        const auto up = between<float>(1000.0, 5.0, 1000.0, 20.0, band_fit::centre);
        EXPECT_NEAR(one_move<1>("Q 5 to 20 at 1 kHz", up, 0, 1000.0, 9600).peak, 0.0, 0.01) << "a Q that rises";
    }

    // An octave up, under a tone half way.
    //
    // @relation(CAT-FILTER-BANK-029, scope=function)
    TEST(filter_bank_limits, ACentreThatMovesPassesWhatLiesBetween) {
        const auto up =
            between<float>(1000.0, static_cast<double>(third_q), 2000.0, static_cast<double>(third_q), band_fit::edges);
        const auto over = [&up](std::uint32_t length) -> double {
            const double tone  = 1000.0 * std::sqrt(2.0);
            const auto   rest  = table_of<1>(up[0]);
            const auto   there = table_of<1>(up[1]);
            const auto   at    = [&](const auto& t) {
                return std::abs(response_of(t.sections.data(), 1, static_cast<long double>(tone) / 48000.0L));
            };
            const seen got = one_move<1>("1 to 2 kHz", up, length, tone, 9600);
            return got.peak - decibels(std::max(at(rest), at(there)));
        };
        EXPECT_NEAR(over(0), 4.84, 0.03);
        EXPECT_NEAR(over(64), 6.48, 0.03);
        EXPECT_NEAR(over(480), 9.42, 0.03);
        EXPECT_NEAR(over(4800), 10.08, 0.03);
    }

    /// A band taken to 1 kHz at one Q from a centre near the top: a step, and one ramp of 4,800 frames, each
    /// under the tone that came out the most over a step in a search of tones.
    template <std::size_t Sections>
    void from_the_top(double hertz, float q, band_fit fit, double tone, double step, double ramp) {
        const auto        designs = between<float>(hertz, static_cast<double>(q), 1000.0, static_cast<double>(q), fit);
        const std::size_t before  = sized<std::size_t>(48000, 12000);
        EXPECT_NEAR(one_move<Sections>("from the top to 1 kHz", designs, 0, tone, before).peak, step, 0.1) << hertz;
        EXPECT_LT(one_move<Sections>("from the top to 1 kHz", designs, 4800, tone, before).peak, ramp) << hertz;
    }

    // One section's words are at no design louder than 0 dB, and the move is: no bound of what stands still is
    // one of what moves under an input.
    //
    // @relation(CAT-FILTER-BANK-028, CAT-FILTER-BANK-033, scope=function)
    TEST(filter_bank_limits, AStepFromACentreNearTheTopIsFarLouder) {
        from_the_top<1>(20000.0, third_q, band_fit::centre, 20042.0, 11.65, 0.1);
        from_the_top<1>(20000.0, octave_q, band_fit::edges, 23999.0, 12.76, 0.1);
        from_the_top<3>(20000.0, octave_q, band_fit::edges, 17010.0, 22.78, 1.5);
        // The ramp's own loudest tone is not the step's: of 301 from 80 Hz up this one, the most of any here.
        const double q       = static_cast<double>(octave_q);
        const auto   designs = between<float>(20000.0, q, 1000.0, q, band_fit::edges);
        const double most    = one_move<1>("from the top to 1 kHz", designs, 4800, 2155.0, 12000).peak;
        EXPECT_NEAR(most, 0.113, 0.005);
        if constexpr (!emulated) {
            from_the_top<1>(23520.0, third_q, band_fit::centre, 23524.0, 29.97, 0.1);
            from_the_top<1>(23900.0, third_q, band_fit::centre, 23904.0, 43.44, 0.1);
            from_the_top<3>(23900.0, third_q, band_fit::centre, 23904.0, 43.99, 2.6);
        }
    }

    // --- The words between two designs -----------------------------------------------------------

    /// The gain at `tone` of the words `along` of the way from one band's to another's, at rest on them.
    template <std::size_t Sections>
    double on_the_way(double hertz, double q, double to_hertz, double to_q, band_fit fit, double along, double tone) {
        const auto from = table_of<Sections>(one_band<double>(hertz, q, fit)).sections;
        const auto to   = table_of<Sections>(one_band<double>(to_hertz, to_q, fit)).sections;
        std::array<band_section<double>, Sections> words{};
        for (std::size_t s = 0; s < Sections; ++s) {
            words[s].g  = from[s].g + (to[s].g - from[s].g) * along;
            words[s].k  = from[s].k + (to[s].k - from[s].k) * along;
            words[s].m1 = from[s].m1 + (to[s].m1 - from[s].m1) * along;
        }
        const double got =
            decibels(std::abs(response_of(words.data(), Sections, static_cast<long double>(tone) / 48000.0L)));
        std::printf("[ filter bank ] between: %lu sections by the %s, %.1f Hz Q %.4g to %.1f Hz Q %.4g, %.4f of the "
                    "way: %+.2f dB at %.1f Hz\n",
                    count(Sections), fit == band_fit::edges ? "edges" : "centre", hertz, q, to_hertz, to_q, along, got,
                    tone);
        return got;
    }

    // The two designs' own peaks are 0 dB. Bands from 20 Hz to 20 kHz of a Q from 0.35 to 20, and then any a
    // float bank makes at 48 kHz of a Q from 1/16 to 100: the loudest a search found.
    //
    // @relation(CAT-FILTER-BANK-031, scope=function)
    TEST(filter_bank_limits, TheWordsBetweenTwoUnlikeBandsAreFarLouderThanEither) {
        constexpr band_fit c = band_fit::centre;
        constexpr band_fit e = band_fit::edges;
        EXPECT_NEAR(on_the_way<2>(20000.0, 20.0, 20.0, 0.35, c, 0.8811, 6403.4), 14.49, 0.02);
        EXPECT_NEAR(on_the_way<3>(20000.0, 20.0, 20.0, 0.35, c, 0.8799, 6461.1), 21.14, 0.02);
        EXPECT_NEAR(on_the_way<4>(20.0, 0.35, 20000.0, 20.0, c, 0.1229, 6593.9), 34.49, 0.02);
        EXPECT_NEAR(on_the_way<2>(20000.0, 20.0, 7414.0, 0.35, e, 0.1360, 19258.2), 21.80, 0.02);
        EXPECT_NEAR(on_the_way<3>(7414.0, 0.35, 20000.0, 20.0, e, 0.8503, 19008.1), 24.21, 0.02);
        EXPECT_NEAR(on_the_way<4>(20000.0, 20.0, 7414.0, 0.35, e, 0.1412, 22080.8), 46.30, 0.02);
        EXPECT_NEAR(on_the_way<2>(23995.1, 69.96, 76.9, 0.0625, c, 0.9751, 23802.5), 42.21, 0.05);
        EXPECT_NEAR(on_the_way<3>(79.9, 0.0625, 23993.7, 49.99, c, 0.0251, 23748.8), 48.26, 0.05);
        EXPECT_NEAR(on_the_way<4>(23995.0, 38.26, 77.0, 0.0625, c, 0.9756, 23793.4), 90.43, 0.05);
        EXPECT_NEAR(on_the_way<2>(1464.3, 0.0625, 23519.99, 100.0, e, 0.7155, 23370.0), 62.00, 0.05);
        EXPECT_NEAR(on_the_way<3>(77.0, 0.06257, 17917.6, 100.0, e, 0.5038, 13495.8), 48.13, 0.05);
        EXPECT_NEAR(on_the_way<4>(23519.99, 100.0, 1464.3, 0.0625, e, 0.2907, 23470.2), 125.48, 0.05);
    }

    // At one section the words between are never loud: a section's peak is its mix over its damping, and both
    // move as one.
    //
    // @relation(CAT-FILTER-BANK-031, scope=function)
    TEST(filter_bank_limits, OneSectionsWordsAreNeverLoudBetween) {
        for (const band_fit fit : {band_fit::centre, band_fit::edges}) {
            const auto from = table_of<1>(one_band<double>(20000.0, 20.0, fit)).sections[0];
            const auto to   = table_of<1>(one_band<double>(20.0, 0.35, fit)).sections[0];
            for (int i = 0; i <= 64; ++i) {
                const double along = static_cast<double>(i) / 64.0;
                const double k     = from.k + (to.k - from.k) * along;
                const double m1    = from.m1 + (to.m1 - from.m1) * along;
                EXPECT_NEAR(m1 / k, 1.0, 1e-12) << i;
            }
        }
    }

    // --- The designs a host puts between ---------------------------------------------------------

    // A band at 20 Hz whose Q rises through designs a third of an octave apart is loud where each has a buffer
    // of 64 frames, and not where each has 480; and a far move is quieter through sixteen designs than in one
    // ramp as long.
    //
    // @relation(CAT-FILTER-BANK-032, scope=function)
    TEST(filter_bank_limits, ARisingQIsLoudThroughDesignsOf64FramesAndNotOf480) {
        const auto through = [](auto sections, double to_q, std::size_t designs, std::uint32_t length,
                                double tone) -> double {
            const double got =
                moved_under<float, sections.value>(between<float>(20.0, 0.35, 20.0, to_q, band_fit::centre, designs),
                                                   length, tone, 48000, 9600)
                    .peak;
            std::printf("[ filter bank ] designs: 20 Hz, Q 0.35 to %.4g, %lu section(s), %lu designs of %lu frames: "
                        "%+.2f dB at %.1f Hz\n",
                        to_q, count(sections.value), count(designs), static_cast<unsigned long>(length), got, tone);
            return got;
        };
        const std::integral_constant<std::size_t, 2> two;
        const std::integral_constant<std::size_t, 3> three;
        const std::integral_constant<std::size_t, 4> four;
        EXPECT_NEAR(through(two, 0.8819, 4, 64, 7.1), 7.30, 0.05);
        EXPECT_LT(through(two, 0.8819, 4, 480, 7.1), 2.6);
        if constexpr (!emulated) {
            EXPECT_NEAR(through(three, 0.8819, 4, 64, 7.3), 9.13, 0.05);
            EXPECT_NEAR(through(four, 0.7, 3, 64, 7.6), 10.58, 0.05);
            EXPECT_LT(through(three, 0.8819, 4, 480, 7.3), 3.9);
            EXPECT_LT(through(four, 0.7, 3, 480, 7.6), 4.8);
        }
    }

    // A Q that falls at a low centre is loud by the whole rule: a design for each third of an octave of the
    // larger change, 480 frames or more each, all of them over the sharper Q over the lower centre. These are
    // the moves the design's search found loudest at one to four sections, the first two at five times the
    // centre, where a fifth of the frames are the same move.
    //
    // @relation(CAT-FILTER-BANK-032, scope=function)
    TEST(filter_bank_limits, AQThatFallsIsLoudByTheWholeRule) {
        const auto by_rule = [](auto sections, double hertz, double to_hertz, double tone, double memories) -> double {
            constexpr double    from_q  = 20.0;
            constexpr double    to_q    = 0.35;
            const double        thirds  = 3.0 * std::max(std::log2(from_q / to_q), std::log2(hertz / to_hertz));
            const auto          designs = static_cast<std::size_t>(std::ceil(thirds));
            const double        memory  = from_q / to_hertz * filter_bank_support::rate;
            const double        each    = std::ceil(memories * memory / static_cast<double>(designs));
            const std::uint32_t length  = std::max(std::uint32_t{480}, static_cast<std::uint32_t>(each));
            const std::size_t   before  = 4 * static_cast<std::size_t>(memory); // in which it comes to its level
            const auto          through = between<float>(hertz, from_q, to_hertz, to_q, band_fit::centre, designs);
            const double        got     = moved_under<float, sections.value>(through, length, tone, before, 4800).peak;
            std::printf("[ filter bank ] designs: %.1f Hz Q %.4g to %.1f Hz Q %.4g, %lu section(s), %lu designs of %lu "
                        "frames: %+.2f dB at %.1f Hz\n",
                        hertz, from_q, to_hertz, to_q, count(sections.value), count(designs),
                        static_cast<unsigned long>(length), got, tone);
            return got;
        };
        const std::integral_constant<std::size_t, 1> one;
        const std::integral_constant<std::size_t, 2> two;
        const std::integral_constant<std::size_t, 3> three;
        const std::integral_constant<std::size_t, 4> four;
        EXPECT_NEAR(by_rule(one, 100.0, 100.0, 100.0, 1.0), 4.96, 0.03);
        EXPECT_NEAR(by_rule(two, 100.0, 100.0, 98.5, 1.0), 7.50, 0.05);
        if constexpr (!emulated) {
            EXPECT_NEAR(by_rule(three, 32.8, 30.7, 32.1, 1.0), 10.32, 0.1);
            EXPECT_NEAR(by_rule(four, 40.0, 36.9, 39.2, 1.0), 12.59, 0.05);
            EXPECT_NEAR(by_rule(four, 40.0, 36.9, 39.2, 4.0), 6.08, 0.05);
        }
    }

    /// The most any of a sweep of tones comes out at over a move in decibels. A board runs the three of them
    /// where the three moves below are loudest, the coarser sweep it has time for stepping over the last.
    template <std::size_t Sections>
    double loudest(const std::vector<filter_bank_spec<float, 1>>& designs, std::uint32_t length) {
        double most = -1000.0;
        for (int i = 0; i <= 48; ++i) {
            if (emulated && i != 8 && i != 25 && i != 42) {
                continue;
            }
            const double tone = 60.0 * std::pow(16000.0 / 60.0, static_cast<double>(i) / 48.0);
            most              = std::max(most, moved_under<float, Sections>(designs, length, tone, 9600, 9600).peak);
        }
        return most;
    }

    // @relation(CAT-FILTER-BANK-032, scope=function)
    TEST(filter_bank_limits, AFarMoveIsQuieterThroughDesignsBetween) {
        const auto   one     = between<float>(8000.0, 4.318, 125.0, 1.414, band_fit::edges);
        const auto   sixteen = between<float>(8000.0, 4.318, 125.0, 1.414, band_fit::edges, 16);
        const double ramp    = loudest<2>(one, 7680);
        const double many    = loudest<2>(sixteen, 480);
        const double step    = loudest<2>(one, 0);
        std::printf("[ filter bank ] designs: a third at 8 kHz to an octave at 125 Hz, two sections: %+.2f dB by one "
                    "ramp of 7,680 frames, %+.2f through sixteen designs of 480, %+.2f by a step\n",
                    ramp, many, step);
        EXPECT_NEAR(ramp, 4.79, 0.25);
        EXPECT_NEAR(many, 1.51, 0.25);
        EXPECT_NEAR(step, 8.07, 0.25);
    }

    // --- Silence and an input --------------------------------------------------------------------

    /// The energy of one section's memory, over every channel.
    template <typename State>
    double energy_of(const State& st) {
        double sum = 0.0;
        for (const auto& channel : st.ic[0]) {
            for (const double v : {static_cast<double>(channel[0][0]), static_cast<double>(channel[0][1])}) {
                sum += v * v;
            }
        }
        return sum;
    }

    // In silence, under a new design at random every 37 frames, each ramped to over 30: the energy of a band's
    // first section never rises but by its rounding, whatever its words do, and every band comes to rest.
    //
    // @relation(CAT-FILTER-BANK-025, scope=function)
    TEST(filter_bank_limits, InSilenceAFirstSectionsEnergyNeverRises) {
        filter_bank_support::noise source(31);
        const auto                 unit = [&source] { return 0.5 * (source.next() + 1.0); };
        const auto                 next = [&unit]() -> filter_bank_spec<float, 1> {
            const double hertz = 20.0 * std::pow(50.0, unit());
            return one_band<float>(hertz, 2.0 * std::pow(10.0, unit()), band_fit::centre);
        };
        std::array<band_section<float>, 3> rows{};
        rig<shape<float, 2, 1, 3>::ramps>  mine(filter_of<float, 1, 3>(next(), rows));
        static_cast<void>(mine.run(noise_of<float>(2000 * 2, 3)));
        const std::array<float, 2> none{};
        std::array<float, 2>       out{};
        double                     worst  = 0.0;
        double                     before = energy_of(mine.st);
        const double               first  = before;
        for (std::size_t n = 0; n < 9000; ++n) {
            if (n % 37 == 0) {
                mine.set(filter_of<float, 1, 3>(next(), rows), 30);
            }
            mine.run(none.data(), 1, out.data());
            const double now = energy_of(mine.st);
            if (before > 1e-30) {
                worst = std::max(worst, now / before - 1.0);
            }
            before = now;
        }
        std::printf("[ filter bank ] silence: a first section's energy rose by %.1e of itself in a frame at most, and "
                    "fell from %.2g to %.2g over 9,000 frames of moves\n",
                    worst, first, before);
        EXPECT_LT(worst, 3e-7);
        EXPECT_LT(before, first * 1e-6);
        const auto last = one_band<float>(1000.0, 1.0, band_fit::centre);
        mine.set(filter_of<float, 1, 3>(last, rows), 30);
        mine.hold(0.0F, 30);
        mine.hold(0.0F, mine.stage.tail_frames());
        EXPECT_LE(mine.hold(0.0F, 64), filter_bank_support::residue_of(mine.stage.flush_residue()));
    }

    // Three sections at one design and no input: the whole band's energy can rise, as a later section takes
    // what the one ahead of it lets go, so nothing is stated of it but that it comes to rest.
    //
    // @relation(CAT-FILTER-BANK-033, scope=function)
    TEST(filter_bank_limits, AWholeBandsEnergyCanRiseInSilence) {
        std::array<band_section<double>, 3> rows{};
        const auto                          spec = one_band<double>(1000.0, 4.31847, band_fit::centre);
        rig<shape<double, 1, 1, 3>::steps>  mine(filter_of<double, 1, 3>(spec, rows));
        const auto                          whole = [&mine]() -> double {
            double sum = 0.0;
            for (const auto& section : mine.st.ic[0][0]) {
                sum += section[0] * section[0] + section[1] * section[1];
            }
            return sum;
        };
        double x = 1.0;
        double y = 0.0;
        mine.run(&x, 1, &y);
        x            = 0.0;
        double worst = 0.0;
        for (double before = whole(), now = 0.0, n = 0.0; n < 2000.0; n += 1.0, before = now) {
            mine.run(&x, 1, &y);
            now   = whole();
            worst = std::max(worst, now / before - 1.0);
        }
        std::printf("[ filter bank ] silence: a band of three sections at 1 kHz after an impulse: its energy rises by "
                    "%.2e of itself in a frame\n",
                    worst);
        EXPECT_NEAR(worst, 1.06e-2, 1e-4);
    }

    // --- The practical tail ----------------------------------------------------------------------

    // Of the 31 third-octaves the lowest band's ring down, against the count its sections' tails add up to.
    //
    // @relation(CAT-FILTER-BANK-DESIGN-031, scope=function)
    TEST(filter_bank_limits, ThePracticalTailIsASumOfSections) {
        const auto low      = third_octaves<double>();
        const auto measured = [&low](auto sections) -> std::pair<std::size_t, std::size_t> {
            using bank = filter_bank<double, 1, 1, sections.value>;
            std::array<band_section<double>, sections.value> rows{};
            const filter_bank_spec<double, 1> spec{{{low.bands.centre[0]}, {low.bands.q[0]}}, band_fit::edges};
            const bank                        stage(filter_of<double, 1, sections.value>(spec, rows));
            const std::size_t                 stated = stage.practical_tail_frames();
            const std::vector<double>         out    = impulse_of(stage, stated + 512);
            double                            most   = 0.0;
            for (const double v : out) {
                most = std::max(most, std::fabs(v));
            }
            std::size_t last = 0;
            for (std::size_t n = 0; n < out.size(); ++n) {
                last = std::fabs(out[n]) > 1e-6 * most ? n + 1 : last;
            }
            std::printf("[ filter bank ] tail: the 20 Hz third-octave at 48 kHz, %lu section(s): %lu frames stated, "
                        "%lu to 120 dB under the peak of its response\n",
                        count(sections.value), count(stated), count(last));
            return {stated, last};
        };
        const auto one = measured(std::integral_constant<std::size_t, 1>{});
        EXPECT_LE(one.second, one.first);
        EXPECT_GT(one.second * 100, one.first * 90) << "at one section it is the tail";
        if constexpr (!emulated) {
            const auto three = measured(std::integral_constant<std::size_t, 3>{});
            EXPECT_LE(three.second, three.first);
            EXPECT_NEAR(static_cast<double>(three.second), 102926.0, 1100.0);
        }
    }

} // namespace
