/// @file test_filter_bank_design.cpp
/// @brief The filter bank's designs: the two fits against closed forms, the held edge, the order of a
/// band's sections, the default specs, what is refused and which band, the two sizes of design, a
/// table checked, a constant and across a mailbox, the latency and the tails.
//
// Copyright 2026 Timothy Place
//
// The closed forms are filter_bank_support.h's, in long double. A line that opens "[ filter bank ]"
// is a number the requirements quote (requirements/filter_bank_design.sdoc).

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

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/mailbox.h"
#include "catenae/svf_design.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "filter_bank_support.h"
#include "stated_bound_support.h"
#include "third_octaves_tables.h"

namespace {

    using catenae::status;
    using filter_bank_support::asked_for;
    using filter_bank_support::band_fit;
    using filter_bank_support::band_form;
    using filter_bank_support::band_section;
    using filter_bank_support::bits_of;
    using filter_bank_support::count;
    using filter_bank_support::decibels;
    using filter_bank_support::differing;
    using filter_bank_support::edges_of;
    using filter_bank_support::emulated;
    using filter_bank_support::filter_bank;
    using filter_bank_support::filter_bank_design;
    using filter_bank_support::filter_bank_numbers;
    using filter_bank_support::filter_bank_spec;
    using filter_bank_support::filter_bank_table;
    using filter_bank_support::filter_of;
    using filter_bank_support::form_of;
    using filter_bank_support::is_held;
    using filter_bank_support::name_of;
    using filter_bank_support::octaves;
    using filter_bank_support::one_band;
    using filter_bank_support::ramped_filter_bank_design;
    using filter_bank_support::redesign;
    using filter_bank_support::response_of;
    using filter_bank_support::rows_of;
    using filter_bank_support::sized;
    using filter_bank_support::table_of;
    using filter_bank_support::third_octaves;
    using filter_bank_support::vocoder;

    template <typename S>
    class filter_bank_designs : public ::testing::Test {};
    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(filter_bank_designs, formats, );

    template <typename S>
    constexpr bool is_float = std::is_same<S, float>::value;

    /// The status a table's maker gives, or -1 for a table.
    template <typename Table, typename Spec>
    int status_of(const Spec& spec) {
        const auto made = Table::from_spec(spec);
        return made.has_value() ? -1 : static_cast<int>(made.error());
    }

    constexpr int out_of_range = static_cast<int>(status::out_of_range);
    constexpr int invalid      = static_cast<int>(status::invalid_argument);

    // --- The spec --------------------------------------------------------------------------------

    // @relation(CAT-FILTER-BANK-DESIGN-001, scope=function)
    TYPED_TEST(filter_bank_designs, ASpecIsAListAndHowItIsRead) {
        using sample = TypeParam;
        using spec_t = filter_bank_spec<sample, 3>;
        static_assert(std::is_same<typename spec_t::real, sample>::value, "its type");
        static_assert(std::is_aggregate<spec_t>::value, "an aggregate");
        constexpr catenae::normalized_bands<sample, 3> list{{sample(0.01), sample(0.02), sample(0.1)},
                                                            {sample(1), sample(2), sample(3)}};
        constexpr spec_t                               spec = spec_t{}.with_bands(list).with_fit(band_fit::centre);
        static_assert(spec.bands.q[2] > sample(2.5) && spec.fit == band_fit::centre, "a constant, set by name");
        static_assert(spec_t{}.fit == band_fit::edges, "by its edges unless it says");
        EXPECT_EQ(differing(spec.bands.centre, list.centre), 0U);
        EXPECT_EQ(differing(spec.bands.q, list.q), 0U);
        // Every row keeps its own Q: the words of a band are its own row's and no other's.
        const auto made = table_of<1>(spec);
        for (std::size_t b = 0; b < 3; ++b) {
            const filter_bank_spec<sample, 1> alone{{{list.centre[b]}, {list.q[b]}}, band_fit::centre};
            EXPECT_EQ(differing(made.sections[b], table_of<1>(alone).sections[0]), 0U) << b;
        }
    }

    // Bands of one ratio's width side by side, the first edge at 50 Hz and the last at 20 kHz.
    //
    // @relation(CAT-FILTER-BANK-DESIGN-002, scope=function)
    TYPED_TEST(filter_bank_designs, ADefaultSpecIsBandsOfOneWidthSideBySide) {
        using sample                                 = TypeParam;
        constexpr filter_bank_spec<sample, 31> spec  = {};
        const double                           near  = is_float<sample> ? 2e-5 : 1e-12;
        const std::array<sample, 32>           edge  = catenae::band_edges(spec.bands);
        const double                           ratio = std::pow(400.0, 1.0 / 31.0);
        EXPECT_NEAR(static_cast<double>(edge[0]) * 48000.0, 50.0, 50.0 * near);
        EXPECT_NEAR(static_cast<double>(edge[31]) * 48000.0, 20000.0, 20000.0 * near);
        for (std::size_t b = 0; b < 31; ++b) {
            EXPECT_NEAR(static_cast<double>(edge[b + 1]) / static_cast<double>(edge[b]), ratio, ratio * near) << b;
            EXPECT_NEAR(static_cast<double>(spec.bands.q[b]), std::sqrt(ratio) / (ratio - 1.0), 200.0 * near) << b;
        }
        constexpr filter_bank_spec<sample, 1> one = {}; // one band is the octave about 1 kHz
        EXPECT_EQ(bits_of(one.bands.centre[0]), bits_of(sample(1000) / sample(48000)));
        EXPECT_NEAR(static_cast<double>(one.bands.q[0]), std::sqrt(2.0), near);
        EXPECT_TRUE((filter_bank<sample, 2, 1, 4>::from_spec({}).has_value()));
        EXPECT_TRUE((filter_bank<sample, 2, 2, 3>::from_spec({}).has_value()));
        EXPECT_TRUE((filter_bank<sample, 2, 10>::from_spec({}).has_value()));
    }

    /// Whether every band of the default list of `bands` bands is designed, each by itself: the list's
    /// own two rules at a count that is a number here and not a type.
    template <typename S, std::size_t Sections>
    bool default_list_made(std::size_t bands) {
        const double ratio = std::pow(400.0, 1.0 / static_cast<double>(bands));
        const double q     = std::sqrt(ratio) / (ratio - 1.0);
        for (std::size_t b = 0; b < bands; ++b) {
            const double at = (static_cast<double>(b) + 0.5) / static_cast<double>(bands);
            if (filter_bank_table<S, 1, Sections>::refused_band(
                    one_band<S>(50.0 * std::pow(400.0, at), q, band_fit::edges))
                == 0) {
                return false;
            }
        }
        return true;
    }

    template <typename S, std::size_t Sections, std::size_t Last>
    void default_is_made_to() {
        // More bands over the same decades are sharper ones, and a section's damping is 1/100 at least, so
        // the counts that are made are those under one that is not.
        std::size_t bands = emulated ? Last - 1 : 2;
        while (bands < 1000 && default_list_made<S, Sections>(bands)) {
            ++bands;
        }
        EXPECT_EQ(bands - 1, Last) << name_of<S>() << ", " << Sections;
        // The type's own default list on either side of it.
        static const filter_bank_spec<S, Last>     made{};
        static const filter_bank_spec<S, Last + 1> past{};
        EXPECT_EQ((filter_bank_table<S, Last, Sections>::refused_band(made)), Last);
        EXPECT_LT((filter_bank_table<S, Last + 1, Sections>::refused_band(past)), Last + 1);
        std::printf("[ filter bank ] default: %s, %lu section(s): made at every count to %lu bands, refused at %lu\n",
                    name_of<S>(), count(Sections), count(bands - 1), count(bands));
    }

    // @relation(CAT-FILTER-BANK-DESIGN-023, scope=function)
    TYPED_TEST(filter_bank_designs, ADefaultSpecIsMadeToTheCountItsSharpestSectionHolds) {
        default_is_made_to<TypeParam, 1, 599>();
        default_is_made_to<TypeParam, 2, 423>();
        default_is_made_to<TypeParam, 3, 299>();
        default_is_made_to<TypeParam, 4, 229>();
    }

    // --- The words against the closed forms ------------------------------------------------------

    /// Each band's response from its words against the Butterworth band-pass of the spec's own numbers,
    /// from two octaves under its centre to two over, as far as 0.499 of the rate: the worst difference as a complex
    /// number's magnitude, so that a skirt is held as closely as the band.
    template <std::size_t Sections, typename S, std::size_t Bands>
    double off_the_closed_form(const filter_bank_spec<S, Bands>& spec) {
        const auto  made  = table_of<Sections>(spec);
        const int   steps = sized(200, 24);
        long double worst = 0.0L;
        for (std::size_t b = 0; b < Bands; ++b) {
            const band_form form = form_of(spec.bands.centre[b], spec.bands.q[b], spec.fit);
            for (int i = -steps; i <= steps; ++i) {
                const long double f =
                    std::min(static_cast<long double>(spec.bands.centre[b])
                                 * std::exp2(2.0L * static_cast<long double>(i) / static_cast<long double>(steps)),
                             0.499L);
                const long double got  = std::abs(response_of(&made.sections[b * Sections], Sections, f));
                const long double want = form.gain(Sections, f);
                worst                  = std::max(worst, std::fabs(got - want) / want);
            }
        }
        return decibels(1.0L + worst);
    }

    template <std::size_t Sections, typename S>
    void words_are_the_closed_form() {
        for (const band_fit fit : {band_fit::edges, band_fit::centre}) {
            const double third = off_the_closed_form<Sections>(third_octaves<S>().with_fit(fit));
            const double tenth = off_the_closed_form<Sections>(octaves<S>().with_fit(fit));
            const double sharp = off_the_closed_form<Sections>(vocoder<S>().with_fit(fit));
            std::printf("[ filter bank ] words: %s, %lu section(s), by the %s: within %.2e, %.2e and %.2e dB of the "
                        "closed form over 31 third-octaves, ten octaves and 24 bands of Q 20\n",
                        name_of<S>(), count(Sections), fit == band_fit::edges ? "edges" : "centre", third, tenth,
                        sharp);
            const double bound = is_float<S> ? 2e-3 : 1e-10;
            EXPECT_LT(third, bound);
            EXPECT_LT(tenth, bound);
            EXPECT_LT(sharp, bound);
        }
    }

    // @relation(CAT-FILTER-BANK-DESIGN-003, CAT-FILTER-BANK-DESIGN-004, CAT-FILTER-BANK-DESIGN-007, scope=function)
    TYPED_TEST(filter_bank_designs, TheWordsAreTheClosedForm) {
        words_are_the_closed_form<1, TypeParam>();
        words_are_the_closed_form<2, TypeParam>();
        words_are_the_closed_form<3, TypeParam>();
        words_are_the_closed_form<4, TypeParam>();
    }

    // By its edges a band is half its power at the two frequencies its centre and its Q place, at any
    // count of sections and any rate; by its centre its peak is on the centre.
    //
    // @relation(CAT-FILTER-BANK-DESIGN-003, CAT-FILTER-BANK-DESIGN-004, scope=function)
    TYPED_TEST(filter_bank_designs, WhereTheTwoFitsPutABand) {
        using sample      = TypeParam;
        const double near = is_float<sample> ? 2e-3 : 1e-10;
        for (const double at : {48000.0, 96000.0}) {
            const auto spec = third_octaves<sample>(at);
            const auto over = [&](auto sections) {
                const auto by_edges  = table_of<sections.value>(spec);
                const auto by_centre = table_of<sections.value>(spec.with_fit(band_fit::centre));
                for (std::size_t b = 0; b < 31; ++b) {
                    const std::size_t row = b * sections.value;
                    for (const long double edge : edges_of(spec.bands.centre[b], spec.bands.q[b])) {
                        EXPECT_NEAR(decibels(std::abs(response_of(&by_edges.sections[row], sections.value, edge))),
                                    decibels(std::sqrt(0.5L)), near);
                    }
                    EXPECT_NEAR(decibels(std::abs(response_of(&by_centre.sections[row], sections.value,
                                                              static_cast<long double>(spec.bands.centre[b])))),
                                0.0, near);
                }
            };
            over(std::integral_constant<std::size_t, 1>{});
            over(std::integral_constant<std::size_t, 4>{});
        }
    }

    // @relation(CAT-FILTER-BANK-DESIGN-008, scope=function)
    TYPED_TEST(filter_bank_designs, TheOrderOfABandsSections) {
        using sample     = TypeParam;
        const auto spec  = third_octaves<sample>();
        const auto one   = table_of<1>(spec);
        const auto two   = table_of<2>(spec);
        const auto three = table_of<3>(spec);
        const auto four  = table_of<4>(spec);
        for (std::size_t b = 0; b < 31; ++b) {
            const sample g0 = one.sections[b].g;
            const sample d  = one.sections[b].k;
            EXPECT_EQ(bits_of(one.sections[b].m1), bits_of(d)) << "one section's mix is its k";
            EXPECT_EQ(differing(three.sections[b * 3], one.sections[b]), 0U) << "the real pole's section first";
            const auto pair = [&](const band_section<sample>* at) {
                EXPECT_LT(at[0].g, g0) << "the lower corner first";
                EXPECT_GT(at[1].g, g0);
                EXPECT_EQ(bits_of(at[0].k), bits_of(at[1].k)) << "of one damping";
                EXPECT_GT(at[0].m1, at[1].m1);
            };
            pair(&two.sections[b * 2]);
            pair(&three.sections[b * 3 + 1]);
            pair(&four.sections[b * 4]);
            pair(&four.sections[b * 4 + 2]);
            EXPECT_GT(four.sections[b * 4].k, four.sections[b * 4 + 2].k) << "the more damped pair first";
        }
        for (const band_section<sample>& s : four.sections) {
            const auto derived = catenae::detail::svf_derived(s.g, s.k);
            EXPECT_EQ(bits_of(s.a1), bits_of(derived[0]));
            EXPECT_EQ(bits_of(s.a2), bits_of(derived[1]));
        }
    }

    // --- The held edge ---------------------------------------------------------------------------

    /// The -3 dB frequency of a band's words between two frequencies, by bisection.
    template <typename S>
    long double half_power_at(const band_section<S>* words, std::size_t sections, long double low, long double high) {
        const auto power  = [&](long double f) { return std::norm(response_of(words, sections, f)); };
        const bool rising = power(low) < power(high);
        for (int i = 0; i < 80; ++i) {
            const long double middle                        = (low + high) / 2.0L;
            ((power(middle) < 0.5L) == rising ? low : high) = middle;
        }
        return (low + high) / 2.0L;
    }

    /// What a band's words pass of pink noise, over the power pink noise has in the width the band's Q
    /// asks: the integral of the squared gain over the logarithm of frequency, to Nyquist.
    template <typename S>
    double pink_through(const band_section<S>* words, std::size_t sections, S centre, S q) {
        const long double c      = static_cast<long double>(centre);
        const long double h      = 1.0L / (2.0L * static_cast<long double>(q));
        const long double asked  = 2.0L * std::log(std::sqrt(1.0L + h * h) + h);
        const long double bottom = std::log(c / 1024.0L);
        const int         steps  = sized(20000, 1000);
        const long double each   = (std::log(0.5L) - bottom) / static_cast<long double>(steps);
        long double       sum    = 0.0L;
        for (int i = 0; i < steps; ++i) {
            sum +=
                std::norm(response_of(words, sections, std::exp(bottom + (static_cast<long double>(i) + 0.5L) * each)));
        }
        return decibels(sum * each / asked) / 2.0;
    }

    /// A list at 44.1 kHz, whose last band alone is held; how far under the middle band it reads pink
    /// noise, which must be `low` to a hundredth, and its gain at the list's centre, `at_centre`.
    template <std::size_t Sections, typename S, std::size_t Bands>
    void its_last_is_held(const filter_bank_spec<S, Bands>& spec, double low, double at_centre) {
        using table_t     = filter_bank_table<S, Bands, Sections>;
        const double hz   = 44100.0;
        const auto   made = table_of<Sections>(spec);
        EXPECT_EQ(table_t::refused_band(spec), Bands) << "no band is refused";
        filter_bank_spec<S, Bands - 1> under{};
        for (std::size_t b = 0; b < Bands; ++b) {
            EXPECT_EQ(is_held(spec.bands.centre[b], spec.bands.q[b]), b + 1 == Bands) << b;
            if (b + 1 < Bands) {
                under.bands.centre[b] = spec.bands.centre[b];
                under.bands.q[b]      = spec.bands.q[b];
            }
        }
        // The bands under it are the list's: a bank of them alone has their words bit for bit.
        const auto  rest      = table_of<Sections>(under);
        std::size_t different = 0;
        for (std::size_t i = 0; i < rest.sections.size(); ++i) {
            different += differing(rest.sections[i], made.sections[i]);
        }
        EXPECT_EQ(different, 0U);

        const std::size_t last  = Bands - 1;
        const auto* const words = &made.sections[last * Sections];
        const S           c     = spec.bands.centre[last];
        const S           q     = spec.bands.q[last];
        const auto        asked = edges_of(c, q);
        const long double peak  = form_of(c, q, band_fit::edges).peak();
        const double      from  = static_cast<double>(half_power_at(words, Sections, asked[0] * 0.8L, peak));
        const double      to    = static_cast<double>(half_power_at(words, Sections, peak, 0.4999L));
        const double      near  = is_float<S> ? 2e-5 : 1e-9;
        EXPECT_NEAR(from, static_cast<double>(asked[0]), near);
        EXPECT_NEAR(to, 0.49, near);
        const double centre = decibels(std::abs(response_of(words, Sections, static_cast<long double>(c))));
        const double pink   = pink_through(&made.sections[Bands / 2 * Sections], Sections, spec.bands.centre[Bands / 2],
                                           spec.bands.q[Bands / 2])
                            - pink_through(words, Sections, c, q);
        std::printf("[ filter bank ] held: %s, %lu bands at 44.1 kHz, %lu section(s): %.0f to %.0f Hz, %.0f wide of "
                    "%.0f, a Q of %.4f of %.4f, the peak at %.0f Hz; %+.2f dB at the list's centre, pink noise %.2f "
                    "dB low\n",
                    name_of<S>(), count(Bands), count(Sections), from * hz, to * hz, (to - from) * hz,
                    static_cast<double>(c / q) * hz, std::sqrt(from * to) / (to - from), static_cast<double>(q),
                    static_cast<double>(peak) * hz, centre, pink);
        EXPECT_NEAR(pink, low, 0.012);
        EXPECT_NEAR(centre, at_centre, 0.006);
    }

    // @relation(CAT-FILTER-BANK-DESIGN-005, CAT-FILTER-BANK-DESIGN-024, scope=function)
    TYPED_TEST(filter_bank_designs, TheTopBandOfEitherListIsHeldAt44100) {
        using sample = TypeParam;
        its_last_is_held<1>(third_octaves<sample>(44100.0), 0.75, -0.38);
        its_last_is_held<2>(third_octaves<sample>(44100.0), 0.69, -0.04);
        its_last_is_held<3>(third_octaves<sample>(44100.0), 0.71, 0.00);
        its_last_is_held<1>(octaves<sample>(44100.0), 0.61, -0.75);
        its_last_is_held<2>(octaves<sample>(44100.0), 0.34, -0.15);
        its_last_is_held<3>(octaves<sample>(44100.0), 0.27, -0.03);
    }

    // As the centre nears 0.49 of the rate less of the band is left: at 40.75 kHz the 20 kHz one's is at
    // 0.4896.
    //
    // @relation(CAT-FILTER-BANK-DESIGN-024, scope=function)
    TYPED_TEST(filter_bank_designs, AHeldBandReadsLowerAsItsCentreNearsTheEdge) {
        using sample    = TypeParam;
        const auto spec = third_octaves<sample>(40750.0);
        const auto low  = [&](auto sections) {
            const auto made = table_of<sections.value>(spec);
            const auto read = [&](std::size_t b) -> double {
                return pink_through(&made.sections[b * sections.value], sections.value, spec.bands.centre[b],
                                     spec.bands.q[b]);
            };
            const double got = read(15) - read(30);
            std::printf("[ filter bank ] held: %s, 31 bands at 40.75 kHz, %lu section(s): pink noise %.2f dB low\n",
                         name_of<sample>(), count(sections.value), got);
            return got;
        };
        EXPECT_NEAR(low(std::integral_constant<std::size_t, 1>{}), 2.82, 0.02);
        EXPECT_NEAR(low(std::integral_constant<std::size_t, 2>{}), 2.94, 0.02);
        EXPECT_NEAR(low(std::integral_constant<std::size_t, 3>{}), 2.96, 0.02);
    }

    // Whichever band it is, and one whose edge is between 0.49 and the format's highest frequency too;
    // at 48 kHz none of either list; by the centre none.
    //
    // @relation(CAT-FILTER-BANK-DESIGN-005, scope=function)
    TYPED_TEST(filter_bank_designs, AnyBandByItsEdgesIsHeld) {
        using sample = TypeParam;
        static_assert(catenae::filter_bank_highest_edge<sample> < catenae::svf_max_frequency<sample>, "it has one");
        long double top = 0.0L;
        const auto  see = [&top](const auto& spec) {
            for (std::size_t b = 0; b < spec.bands.centre.size(); ++b) {
                EXPECT_FALSE(is_held(spec.bands.centre[b], spec.bands.q[b])) << b;
                top = std::max(top, edges_of(spec.bands.centre[b], spec.bands.q[b])[1]);
            }
        };
        see(third_octaves<sample>());
        see(octaves<sample>());
        std::printf("[ filter bank ] held: %s: none of either list at 48 kHz, whose highest edge is %.4f of it\n",
                    name_of<sample>(), static_cast<double>(top));
        filter_bank_spec<sample, 4> spec{};
        const sample                low  = sample(0.4);
        const sample                high = sample(0.495);
        spec.bands.centre                = {sample(0.01), sample(0.3), sample(0.35), std::sqrt(low * high)};
        spec.bands.q                     = {sample(1), sample(0.5), sample(0.7), std::sqrt(low * high) / (high - low)};
        for (const band_fit fit : {band_fit::edges, band_fit::centre}) {
            const auto made = table_of<1>(spec.with_fit(fit));
            for (std::size_t b = 0; b < 4; ++b) {
                EXPECT_EQ(is_held(spec.bands.centre[b], spec.bands.q[b]), b > 0) << b;
                const band_form form = form_of(spec.bands.centre[b], spec.bands.q[b], fit);
                const double    near = is_float<sample> ? 5e-6 : 1e-13;
                EXPECT_NEAR(static_cast<double>(static_cast<long double>(made.sections[b].g) / form.g0), 1.0, near);
                EXPECT_NEAR(static_cast<double>(static_cast<long double>(made.sections[b].k) * form.g0 / form.width),
                            1.0, near);
                if (fit == band_fit::centre) {
                    EXPECT_EQ(bits_of(made.sections[b].k), bits_of(sample(1) / spec.bands.q[b])) << b;
                }
            }
        }
    }

    // A band whose centre is at or past 0.49 and whose own edges are both in the format's range has
    // nothing left under the held edge, however sharp.
    //
    // @relation(CAT-FILTER-BANK-DESIGN-006, scope=function)
    TYPED_TEST(filter_bank_designs, ACentrePastTheHeldEdgeIsRefusedHoweverSharp) {
        using sample                                         = TypeParam;
        using table_t                                        = filter_bank_table<sample, 1>;
        const sample                               held      = catenae::filter_bank_highest_edge<sample>;
        const std::array<std::array<sample, 2>, 5> past_edge = {{{sample(0.490245), sample(87.7)},
                                                                 {sample(0.491018), sample(55.5)},
                                                                 {sample(0.4925), sample(100)},
                                                                 {held, sample(4)},
                                                                 {std::nextafter(held, sample(1)), sample(1)}}};
        for (const auto& band : past_edge) {
            const filter_bank_spec<sample, 1> spec{{{band[0]}, {band[1]}}, band_fit::edges};
            EXPECT_EQ(status_of<table_t>(spec), out_of_range) << static_cast<double>(band[0]);
            EXPECT_EQ(status_of<table_t>(spec.with_fit(band_fit::centre)), -1) << "by its centre it is made";
        }
        for (const sample q : {sample(4), sample(100)}) {
            const filter_bank_spec<sample, 1> spec{{{std::nextafter(held, sample(0))}, {q}}, band_fit::edges};
            EXPECT_EQ(status_of<table_t>(spec), -1) << "under it, one is";
        }
    }

    // --- What is refused, and which band ---------------------------------------------------------

    // @relation(CAT-FILTER-BANK-DESIGN-009, scope=function)
    TYPED_TEST(filter_bank_designs, ANumberThatIsNoneIsInvalid) {
        using sample    = TypeParam;
        using table_t   = filter_bank_table<sample, 31>;
        const auto good = third_octaves<sample>();
        for (const sample bad : {sample(0), sample(-1), std::numeric_limits<sample>::infinity(),
                                 std::numeric_limits<sample>::quiet_NaN()}) {
            for (const band_fit fit : {band_fit::edges, band_fit::centre}) {
                auto q       = good.with_fit(fit);
                q.bands.q[3] = bad;
                EXPECT_EQ(status_of<table_t>(q), invalid);
                EXPECT_EQ(table_t::refused_band(q), 3U);
                auto c             = good.with_fit(fit);
                c.bands.centre[29] = bad;
                EXPECT_EQ(status_of<table_t>(c), invalid);
                EXPECT_EQ(table_t::refused_band(c), 29U);
            }
        }
    }

    // @relation(CAT-FILTER-BANK-DESIGN-010, CAT-FILTER-BANK-DESIGN-012, scope=function)
    TYPED_TEST(filter_bank_designs, ABandNoSectionHoldsIsOutOfRange) {
        using sample    = TypeParam;
        using table_t   = filter_bank_table<sample, 31>;
        const auto good = third_octaves<sample>();
        EXPECT_EQ(table_t::refused_band(good), 31U) << "none";
        // A lower edge under the format's lowest corner; by its centre that band stands, and one whose
        // centre is under it does not, nor one over the highest.
        auto low            = good;
        low.bands.centre[0] = catenae::svf_min_frequency<sample> * sample(1.05);
        EXPECT_EQ(status_of<table_t>(low), out_of_range);
        EXPECT_EQ(table_t::refused_band(low), 0U);
        low.fit = band_fit::centre;
        EXPECT_EQ(status_of<table_t>(low), -1);
        low.bands.centre[0] = catenae::svf_min_frequency<sample> * sample(0.9);
        EXPECT_EQ(status_of<table_t>(low), out_of_range);
        EXPECT_EQ(table_t::refused_band(low), 0U);
        auto high             = good.with_fit(band_fit::centre);
        high.bands.centre[30] = sample(0.49995);
        if (is_float<sample>) {
            EXPECT_EQ(table_t::refused_band(high), 30U);
        }
        high.bands.centre[30] = sample(0.5);
        EXPECT_EQ(status_of<table_t>(high), out_of_range);
        EXPECT_EQ(table_t::refused_band(high), 30U);
        // Past the whole rate the tangent comes round again, and such a centre is no less refused.
        high.bands.centre[30] = sample(1.1);
        EXPECT_EQ(status_of<table_t>(high), out_of_range);
        EXPECT_EQ(table_t::refused_band(high), 30U);
        // A damping under 1/100.
        auto sharp       = good.with_fit(band_fit::centre);
        sharp.bands.q[7] = sample(100.5);
        EXPECT_EQ(status_of<table_t>(sharp), out_of_range);
        EXPECT_EQ(table_t::refused_band(sharp), 7U);
        // Read by its edges near the top a wide band's damping is over 16, its Q over 1/16.
        auto wide             = good;
        wide.bands.centre[12] = sample(0.2);
        wide.bands.q[12]      = sample(0.0626);
        EXPECT_EQ(status_of<table_t>(wide), out_of_range);
        EXPECT_EQ(table_t::refused_band(wide), 12U);
        // The first band refused is the one named, and its status the one returned.
        auto two        = good;
        two.bands.q[20] = sample(0);
        two.bands.q[9]  = sample(0.01);
        EXPECT_EQ(table_t::refused_band(two), 9U);
        EXPECT_EQ(status_of<table_t>(two), out_of_range);
    }

    /// A Q under 1/16 is refused at this count of sections by either reading; one of 1/16 is made at the
    /// even counts, which have no section as wide as the band, and by the centre at every one.
    template <std::size_t Sections, typename S>
    void a_q_under_a_sixteenth_is_refused() {
        using table_t = filter_bank_table<S, 1, Sections>;
        for (const double hertz : {200.0, 1000.0, 12000.0}) {
            for (const band_fit fit : {band_fit::edges, band_fit::centre}) {
                auto spec = one_band<S>(hertz, 0.0625, fit);
                if (fit == band_fit::centre || Sections % 2 == 0) {
                    EXPECT_EQ(status_of<table_t>(spec), -1) << hertz << ", " << Sections;
                }
                spec.bands.q[0] = std::nextafter(S(0.0625), S(0));
                EXPECT_EQ(status_of<table_t>(spec), out_of_range) << hertz << ", " << Sections;
                EXPECT_EQ(table_t::refused_band(spec), 0U);
                spec.bands.q[0] = S(0.01);
                EXPECT_EQ(status_of<table_t>(spec), out_of_range) << hertz << ", " << Sections;
            }
        }
    }

    // @relation(CAT-FILTER-BANK-DESIGN-011, scope=function)
    TYPED_TEST(filter_bank_designs, AQUnderASixteenthIsRefusedAtEveryCount) {
        a_q_under_a_sixteenth_is_refused<1, TypeParam>();
        a_q_under_a_sixteenth_is_refused<2, TypeParam>();
        a_q_under_a_sixteenth_is_refused<3, TypeParam>();
        a_q_under_a_sixteenth_is_refused<4, TypeParam>();
    }

    /// The sharpest Q made at `hertz`, to a hundredth.
    template <std::size_t Sections>
    double sharpest(double hertz, band_fit fit) {
        const auto made = [&](int hundredths) -> bool {
            return filter_bank_table<double, 1, Sections>::refused_band(
                       one_band<double>(hertz, static_cast<double>(hundredths) / 100.0, fit))
                   == 1;
        };
        int low  = 1000;
        int high = 40000;
        while (high - low > 1) { // a sharper band's sections are less damped, so one bound parts them
            const int middle            = (low + high) / 2;
            (made(middle) ? low : high) = middle;
        }
        const double q = static_cast<double>(low) / 100.0;
        std::printf("[ filter bank ] range: a band at %.0f Hz by its %s, %lu section(s): the sharpest Q %.2f\n", hertz,
                    fit == band_fit::edges ? "edges" : "centre", count(Sections), q);
        return q;
    }

    // @relation(CAT-FILTER-BANK-DESIGN-010, scope=function)
    TEST(filter_bank_design_range, TheSharpestBandOfEachCount) {
        EXPECT_NEAR(sharpest<1>(1000.0, band_fit::centre), 100.0, 1e-9);
        EXPECT_NEAR(sharpest<2>(1000.0, band_fit::centre), 70.70, 1e-9);
        EXPECT_NEAR(sharpest<3>(1000.0, band_fit::centre), 49.99, 1e-9);
        EXPECT_NEAR(sharpest<4>(1000.0, band_fit::centre), 38.26, 1e-9);
        EXPECT_NEAR(sharpest<1>(10000.0, band_fit::edges), 135.51, 1e-9);
        EXPECT_NEAR(sharpest<2>(10000.0, band_fit::edges), 95.82, 1e-9);
        EXPECT_NEAR(sharpest<3>(10000.0, band_fit::edges), 67.75, 1e-9);
        EXPECT_NEAR(sharpest<4>(10000.0, band_fit::edges), 51.85, 1e-9);
    }

    /// What the 31 third-octave bands come to at `at` hertz: -2 where `at_rate()` refuses the list, else
    /// the first band refused.
    template <typename S, std::size_t Sections>
    int list_at(double at, band_fit fit) {
        const auto list = catenae::at_rate<S>(*catenae::standard_bands<31>(S(20), S(20000)), S(at));
        if (!list.has_value()) {
            return -2;
        }
        return static_cast<int>(filter_bank_table<S, 31, Sections>::refused_band(filter_bank_spec<S, 31>{*list, fit}));
    }

    // @relation(CAT-FILTER-BANK-DESIGN-027, scope=function)
    TYPED_TEST(filter_bank_designs, TheRatesThatHoldTheThirdOctaves) {
        using sample    = TypeParam;
        const auto over = [](double at) -> std::array<int, 4> {
            return {list_at<sample, 1>(at, band_fit::edges), list_at<sample, 3>(at, band_fit::edges),
                    list_at<sample, 1>(at, band_fit::centre), list_at<sample, 3>(at, band_fit::centre)};
        };
        const std::array<int, 4> none  = {-2, -2, -2, -2};
        const std::array<int, 4> every = {31, 31, 31, 31};
        EXPECT_EQ(over(22050.0), none);
        EXPECT_EQ(over(32000.0), none);
        const std::array<int, 4> top = {30, 30, 31, 31}; // its centre past 0.49 of the rate
        EXPECT_EQ(over(40500.0), top);
        for (const double at : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0}) {
            EXPECT_EQ(over(at), every) << at;
        }
        if (is_float<sample>) {
            const std::array<int, 4> bottom = {0, 0, 31, 0}; // float's lowest corner is 19.2 Hz there
            EXPECT_EQ(over(192000.0), bottom);
            EXPECT_EQ(over(384000.0), none);
        }
        else {
            EXPECT_EQ(over(192000.0), every);
            EXPECT_EQ(over(384000.0), every);
        }
    }

    // --- The two sizes of design -----------------------------------------------------------------

    template <typename S, std::size_t Bands, std::size_t Sections, std::size_t Bytes, bool Held>
    constexpr bool is_sized() {
        using design = filter_bank_design<S, Bands, Sections>;
        using ramped = ramped_filter_bank_design<S, Bands, Sections>;
        static_assert(sizeof(filter_bank_table<S, Bands, Sections>) == Bytes, "the table's size, on every target");
        static_assert(design::holds_by_value == Held && ramped::holds_by_value == Held, "held at 512 bytes or less");
        static_assert(catenae::holds_view<design>::value == !Held && catenae::holds_view<ramped>::value == !Held,
                      "a view says so");
        static_assert(catenae::holds_view<filter_bank<S, 1, Bands, Sections>>::value == !Held, "and so does a bank");
        static_assert(catenae::holds_view<filter_bank<S, 1, Bands, Sections, redesign::ramps>>::value == !Held,
                      "in either form");
        static_assert(!catenae::holds_view<filter_bank_table<S, Bands, Sections>>::value, "a table owns its words");
        static_assert(sizeof(ramped) <= catenae::max_configuration_bytes, "within a configuration");
        static_assert(std::is_trivially_copyable<ramped>::value
                          && std::is_trivially_copyable<filter_bank_table<S, Bands, Sections>>::value,
                      "storage");
        return true;
    }

    // @relation(CAT-FILTER-BANK-DESIGN-013, CAT-FILTER-BANK-DESIGN-014, scope=function)
    TEST(filter_bank_design_sizes, ADesignIsHeldTo512BytesAndAViewBeyond) {
        static_assert(is_sized<float, 10, 1, 220, true>() && is_sized<float, 10, 2, 420, true>(), "ten bands");
        static_assert(is_sized<float, 24, 1, 500, true>() && is_sized<float, 25, 1, 520, false>(), "the edge in float");
        static_assert(is_sized<float, 31, 1, 640, false>() && is_sized<float, 31, 3, 1880, false>(), "31 bands");
        static_assert(is_sized<double, 10, 1, 424, true>() && is_sized<double, 12, 1, 504, true>(), "in double");
        static_assert(is_sized<double, 13, 1, 544, false>() && is_sized<double, 31, 3, 3744, false>(), "beyond");
        // A held design is a copy; one that views reads its caller's storage.
        std::array<band_section<float>, 10> ten{};
        const auto                          held = filter_of<float, 10, 1>(octaves<float>(), ten);
        EXPECT_NE(static_cast<const void*>(held.data()), static_cast<const void*>(ten.data()));
        std::array<band_section<float>, 31> many{};
        const auto                          viewed = filter_of<float, 31, 1>(third_octaves<float>(), many);
        EXPECT_EQ(static_cast<const void*>(viewed.data()), static_cast<const void*>(many.data()));
        EXPECT_EQ(static_cast<const void*>(&viewed.section(30, 0)), static_cast<const void*>(&many[30]));
        EXPECT_EQ(differing(many, table_of<1>(third_octaves<float>()).sections), 0U) << "the table's words";
        EXPECT_EQ(differing(rows_of(held), table_of<1>(octaves<float>()).sections), 0U);
    }

    // @relation(CAT-FILTER-BANK-DESIGN-015, scope=function)
    TYPED_TEST(filter_bank_designs, ARefusedSpecLeavesTheTableAsItWas) {
        using sample = TypeParam;
        using design = filter_bank_design<sample, 31>;
        using ramped = ramped_filter_bank_design<sample, 31>;
        std::array<band_section<sample>, 31> table{};
        const auto                           good = design::from_spec(third_octaves<sample>(), table);
        ASSERT_TRUE(good.has_value());
        const auto before = table;
        const auto past   = third_octaves<sample>(40500.0); // refused at its last band, thirty designed before it
        ASSERT_EQ((filter_bank_table<sample, 31>::refused_band(past)), 30U);
        const auto refused = design::from_spec(past, table);
        ASSERT_FALSE(refused.has_value());
        EXPECT_EQ(static_cast<int>(refused.error()), out_of_range);
        EXPECT_FALSE(ramped::from_spec(past, table, 480).has_value());
        const auto too_long = ramped::from_spec(third_octaves<sample>(44100.0), table, (std::uint32_t{1} << 24U) + 1);
        ASSERT_FALSE(too_long.has_value());
        EXPECT_EQ(static_cast<int>(too_long.error()), out_of_range);
        EXPECT_EQ(differing(before, table), 0U) << "no row is written";
        // One that is made writes every row.
        const auto other = design::from_spec(past.with_fit(band_fit::centre), table);
        ASSERT_TRUE(other.has_value());
        for (std::size_t i = 0; i < table.size(); ++i) {
            EXPECT_GT(differing(before[i], table[i]), 0U) << i;
        }
    }

    // --- A table ---------------------------------------------------------------------------------

    /// A table's design refused for each fault put into row `row`, and taken again without it.
    template <typename S, std::size_t Bands, std::size_t Sections>
    void a_fault_is_rejected(const filter_bank_spec<S, Bands>& spec, std::size_t row) {
        using design_t                                          = filter_bank_design<S, Bands, Sections>;
        static filter_bank_table<S, Bands, Sections> table      = {};
        const auto                                   good       = table_of<Sections>(spec);
        const auto                                   is_refused = [&](const char* what) {
            SCOPED_TRACE(what);
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                                                                   static_cast<void>(design_t::from_table(table.sections, table.numbers)));
            table = good;
        };
        const auto words = [&](S g, S k) {
            const auto derived  = catenae::detail::svf_derived(g, k);
            table.sections[row] = {g, k, S(1), derived[0], derived[1]};
        };
        const S nan                = std::numeric_limits<S>::quiet_NaN();
        table                      = good;
        const band_section<S>& own = good.sections[row];
        table.sections[row].m1     = nan;
        is_refused("a mix that is no number");
        table.sections[row].m1 = std::numeric_limits<S>::infinity();
        is_refused("a mix that is not finite");
        table.sections[row].g = nan;
        is_refused("a corner that is no number");
        table.sections[row].a1 = nan;
        is_refused("an a1 that is no number");
        table.sections[row].a2 = nan;
        is_refused("an a2 that is no number");
        words(own.g, S(0.0099));
        is_refused("a damping under 1/100");
        words(own.g, S(16.1));
        is_refused("a damping over 16");
        words(S(1e-9), own.k);
        is_refused("a corner under the format's lowest");
        words(S(1e9), own.k);
        is_refused("a corner over its highest");
        table.sections[row].a1 = own.a1 * (S(1) + S(8) * std::numeric_limits<S>::epsilon());
        is_refused("an a1 that is not its row's");
        table.sections[row].a2 = own.a2 * (S(1) - S(8) * std::numeric_limits<S>::epsilon());
        is_refused("an a2 that is not its row's");
        table.numbers.latency_deviation = -1.0F;
        is_refused("a deviation under 0");
        table.numbers.nominal_latency = std::numeric_limits<float>::quiet_NaN();
        is_refused("a latency that is no number");
        table.numbers.flush_residue = -1.0F;
        is_refused("a residue under 0");
        table.sections[row].a1 = std::nextafter(own.a1, S(2)); // as another compiler's contraction may
        table.sections[row].a2 = std::nextafter(own.a2, S(0));
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(design_t::from_table(table.sections, table.numbers)));
        table            = good;
        const auto taken = design_t::from_table(table.sections, table.numbers);
        EXPECT_EQ(differing(rows_of(taken), good.sections), 0U);
        EXPECT_EQ(taken.numbers().tail_frames, good.numbers.tail_frames);
    }

    // @relation(CAT-FILTER-BANK-DESIGN-017, scope=function)
    TYPED_TEST(filter_bank_designs, ATableOfWordsNoBankRunsIsRejected) {
        for (const std::size_t row : {std::size_t{0}, std::size_t{4}, std::size_t{9}}) {
            a_fault_is_rejected<TypeParam, 10, 1>(octaves<TypeParam>(), row);
        }
        for (const std::size_t row : {std::size_t{0}, std::size_t{61}, std::size_t{92}}) {
            a_fault_is_rejected<TypeParam, 31, 3>(third_octaves<TypeParam>(), row);
        }
    }

    // Where the corner is float's lowest and the damping the least, three and a half last bits of `a1` are
    // over an eighth of what damps the section: such a word is within four of its row's, and the section is
    // refused for its damping. At a corner of 1 kHz the same bits are nothing.
    //
    // @relation(CAT-FILTER-BANK-DESIGN-017, scope=function)
    TEST(filter_bank_design_table, AWordNearItsRowsWhoseDampingIsNotIsRejected) {
        using design_t   = filter_bank_design<float, 1>;
        const auto taken = [](float g, float bits) -> bool {
            const float k       = 0.0101F;
            const auto  derived = catenae::detail::svf_derived(g, k);
            const float a1      = derived[0] - bits * std::numeric_limits<float>::epsilon() * derived[0];
            return catenae::detail::band_section_accepted(band_section<float>{g, k, k, a1, derived[1]});
        };
        const float lowest = 3.16e-4F;
        EXPECT_TRUE(taken(lowest, 0.0F));
        EXPECT_TRUE(taken(lowest, 1.0F));
        EXPECT_FALSE(taken(lowest, 3.5F));
        EXPECT_TRUE(taken(0.065F, 3.5F));

        const auto                derived = catenae::detail::svf_derived(lowest, 0.0101F);
        const float               off     = derived[0] - 3.5F * std::numeric_limits<float>::epsilon() * derived[0];
        const design_t::rows_type rows    = {{{lowest, 0.0101F, 0.0101F, off, derived[1]}}};
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(design_t::from_table(rows, {})));
    }

    /// One band's section at a corner of 0.05 and a damping of 0.5, its last two words its row's.
    template <typename S>
    constexpr band_section<S> a_section() noexcept {
        const auto derived = catenae::detail::svf_derived(S(0.05), S(0.5));
        return {S(0.05), S(0.5), S(0.5), derived[0], derived[1]};
    }

    /// The deviation a design states whose table states this one, in the static form in float and in the
    /// moving form in double; and the residue, the same.
    float table_states_deviation(float deviation) noexcept {
        return filter_bank_design<float, 1>::from_table({{a_section<float>()}}, {1.0F, deviation, 100, 20, 1e-30F})
            .latency()
            .deviation;
    }

    float ramped_table_states_deviation(float deviation) noexcept {
        return ramped_filter_bank_design<double, 1>::from_table({{a_section<double>()}},
                                                                {1.0F, deviation, 100, 20, 1e-30F}, 64)
            .filter.latency()
            .deviation;
    }

    float table_states_residue(float residue) noexcept {
        return filter_bank_design<float, 1>::from_table({{a_section<float>()}}, {1.0F, 0.5F, 100, 20, residue})
            .flush_residue();
    }

    float ramped_table_states_residue(float residue) noexcept {
        return ramped_filter_bank_design<double, 1>::from_table({{a_section<double>()}}, {1.0F, 0.5F, 100, 20, residue},
                                                                64)
            .filter.flush_residue();
    }

    // A deviation or a residue that is not finite or is below 0 is refused, and one that is neither is stated
    // as given, a deviation of -0 as 0, with the thread's flush-to-zero bits set and clear.
    //
    // @relation(CAT-FILTER-BANK-DESIGN-017, scope=function)
    TEST(filter_bank_design_table, ItsBoundsAreCheckedAlikeWhateverTheFlushToZero) {
        using stated_bound_support::states;
        stated_bound_support::expect_checked_alike(&table_states_deviation, states::zero_as_zero);
        stated_bound_support::expect_checked_alike(&ramped_table_states_deviation, states::zero_as_zero);
        stated_bound_support::expect_checked_alike(&table_states_residue, states::as_given);
        stated_bound_support::expect_checked_alike(&ramped_table_states_residue, states::as_given);
        // In a constant the comparison is IEEE's: a deviation of -0 is stated as 0, and a subnormal above 0 as
        // given, as a residue is.
        using design_t                      = filter_bank_design<float, 1>;
        constexpr float               tiny  = std::numeric_limits<float>::denorm_min();
        constexpr design_t::rows_type rows  = {{a_section<float>()}};
        constexpr design_t            below = design_t::from_table(rows, {1.0F, -0.0F, 100, 20, tiny});
        constexpr design_t            above = design_t::from_table(rows, {1.0F, tiny, 100, 20, tiny});
        EXPECT_EQ(stated_bound_support::bits_of(below.latency().deviation), stated_bound_support::k_zero);
        EXPECT_EQ(stated_bound_support::bits_of(above.latency().deviation), stated_bound_support::k_least);
        EXPECT_EQ(stated_bound_support::bits_of(above.flush_residue()), stated_bound_support::k_least);
    }

    // A subnormal bound is what the thread that makes the design reads: zero where it flushes subnormals to
    // zero, so one below 0 is accepted there, a deviation stated as 0 and a residue as given. A subnormal
    // residue above 0, which a double bank's is, is stated as given under either setting.
    //
    // @relation(CAT-FILTER-BANK-DESIGN-032, scope=function)
    TEST(filter_bank_design_table, ASubnormalBoundIsWhatTheThreadReads) {
        using stated_bound_support::states;
        stated_bound_support::expect_a_subnormal_is_what_the_thread_reads(&table_states_deviation,
                                                                          states::zero_as_zero);
        stated_bound_support::expect_a_subnormal_is_what_the_thread_reads(&ramped_table_states_deviation,
                                                                          states::zero_as_zero);
        stated_bound_support::expect_a_subnormal_is_what_the_thread_reads(&table_states_residue, states::as_given);
        stated_bound_support::expect_a_subnormal_is_what_the_thread_reads(&ramped_table_states_residue,
                                                                          states::as_given);
    }

    // Four epsilon of a word are 4 of its last bits where it is a little over a power of two and 7 where it is
    // a little under one: `a1` is 0.988, 0.87 and 0.5025 here.
    //
    // @relation(CAT-FILTER-BANK-DESIGN-017, scope=function)
    TEST(filter_bank_design_table, AWordIsHeldToFourEpsilonOfItsRows) {
        const auto most_taken = [](float g) -> int {
            const float k       = 0.2F;
            const auto  derived = catenae::detail::svf_derived(g, k);
            float       a1      = derived[0];
            int         taken   = -1;
            while (catenae::detail::band_section_accepted(band_section<float>{g, k, k, a1, derived[1]})) {
                a1 = std::nextafter(a1, 0.0F);
                ++taken;
            }
            return taken;
        };
        EXPECT_EQ(most_taken(0.05F), 7);
        EXPECT_EQ(most_taken(0.3F), 6);
        EXPECT_EQ(most_taken(0.9F), 4);
    }

    /// Lists of four bands at random: a centre from 1e-5 to 1/2 of the rate and a Q from 1/20 to 200,
    /// evenly in ratio, by either fit. Every one that is made is one from_table() takes.
    template <std::size_t Sections, typename S>
    void every_table_made_is_taken() {
        using table_t                    = filter_bank_table<S, 4, Sections>;
        const std::size_t          lists = sized<std::size_t>(20000, 200);
        filter_bank_support::noise source(static_cast<std::uint32_t>(11 + Sections));
        const auto                 unit    = [&source] { return 0.5 * (source.next() + 1.0); };
        std::size_t                made    = 0;
        std::size_t                refused = 0;
        for (std::size_t i = 0; i < lists; ++i) {
            // One band's range for the whole list, so that a list is not refused for one band in four.
            const double           centre = 1e-5 * std::pow(5e4, unit());
            const double           q      = 0.05 * std::pow(4e3, unit());
            filter_bank_spec<S, 4> spec{};
            for (std::size_t b = 0; b < 4; ++b) {
                spec.bands.centre[b] = static_cast<S>(centre * (0.9 + 0.2 * unit()));
                spec.bands.q[b]      = static_cast<S>(q * (0.9 + 0.2 * unit()));
            }
            spec.fit         = (i & 1U) != 0 ? band_fit::edges : band_fit::centre;
            const auto table = table_t::from_spec(spec);
            if (!table.has_value()) {
                continue;
            }
            ++made;
            bool taken = catenae::detail::filter_bank_numbers_accepted(table->numbers);
            for (const band_section<S>& section : table->sections) {
                taken = taken && catenae::detail::band_section_accepted(section);
            }
            refused += taken ? std::size_t{0} : std::size_t{1};
        }
        EXPECT_GT(made, lists / 20) << "the designer does not refuse them all";
        EXPECT_EQ(refused, 0U) << Sections;
    }

    // @relation(CAT-FILTER-BANK-DESIGN-017, scope=function)
    TYPED_TEST(filter_bank_designs, EveryTableTheDesignerMakesIsTaken) {
        every_table_made_is_taken<1, TypeParam>();
        every_table_made_is_taken<2, TypeParam>();
        every_table_made_is_taken<3, TypeParam>();
        every_table_made_is_taken<4, TypeParam>();
    }

    // The example's table, 93 sections in ROM behind a view, and one of two sections held.
    //
    // @relation(CAT-FILTER-BANK-DESIGN-016, scope=function)
    TEST(filter_bank_design_table, ADesignFromATableIsAConstant) {
        constexpr filter_bank<float, 1, 31, 3> analyzer{example::third_octaves_design};
        static_assert(analyzer.design().data() == example::third_octaves_sections.data(), "a view of the constant");
        static_assert(example::third_octaves_ramped.ramp_frames == 480, "and the moving form's");
        static_assert(analyzer.design().tail_frames() == example::third_octaves_numbers.tail_frames, "its numbers");
        using two         = filter_bank_design<float, 2>;
        constexpr auto of = [](float g) -> band_section<float> {
            const auto derived = catenae::detail::svf_derived(g, 0.25F);
            return {g, 0.25F, 0.25F, derived[0], derived[1]};
        };
        constexpr two::rows_type           rows{{of(0.002F), of(0.004F)}};
        constexpr filter_bank<float, 1, 2> held{two::from_table(rows, {})};
        static_assert(held.design().section(1, 0).k > 0.2F, "read in a constant expression");
        constexpr auto ramped =
            filter_bank<float, 1, 2, 1, redesign::ramps>(ramped_filter_bank_design<float, 2>::from_table(rows, {}, 9));
        static_assert(ramped.design().ramp_frames == 9 && ramped.design().filter.section(0, 0).k > 0.2F, "held too");
        // The example's words are the designer's of its spec to a few last bits, and its tails and residue
        // no less than the designer's.
        const auto made = table_of<3>(example::third_octaves_spec);
        for (std::size_t i = 0; i < made.sections.size(); ++i) {
            const auto close = [i](float a, float b) {
                EXPECT_NEAR(static_cast<double>(a) / static_cast<double>(b), 1.0, 4e-6) << i;
            };
            close(made.sections[i].g, example::third_octaves_sections[i].g);
            close(made.sections[i].k, example::third_octaves_sections[i].k);
            close(made.sections[i].m1, example::third_octaves_sections[i].m1);
        }
        const filter_bank_numbers& rom = example::third_octaves_numbers;
        EXPECT_NEAR(static_cast<double>(rom.nominal_latency), static_cast<double>(made.numbers.nominal_latency), 0.1);
        EXPECT_NEAR(static_cast<double>(rom.latency_deviation), static_cast<double>(made.numbers.latency_deviation),
                    0.1);
        EXPECT_GE(rom.tail_frames, made.numbers.tail_frames);
        EXPECT_LT(rom.tail_frames, made.numbers.tail_frames + 1000);
        EXPECT_GE(rom.practical_tail_frames, made.numbers.practical_tail_frames);
        EXPECT_LT(rom.practical_tail_frames, made.numbers.practical_tail_frames + 1000);
        EXPECT_GE(rom.flush_residue, made.numbers.flush_residue);
        EXPECT_LE(rom.flush_residue, 2.0F * made.numbers.flush_residue);
    }

    /// What a control thread posts for a bank that ramps: the table, which owns its words, and the length.
    struct bank_message {
        filter_bank_table<float, 31, 3> table;
        std::uint32_t                   ramp_frames;
    };

    // A design past 512 bytes is a view, which no mailbox carries (tests/compile_fail/
    // filter_bank_mailbox_of_a_view.cpp). Its table crosses, into storage of the audio side's.
    //
    // @relation(CAT-FILTER-BANK-DESIGN-018, CAT-MAILBOX-004, scope=function)
    TEST(filter_bank_design_table, ATableCrossesAMailboxAndItsDesignIsMadeOverItThere) {
        using bank_t   = filter_bank<float, 1, 31, 3, redesign::ramps>;
        using design_t = bank_t::design_type;
        static_assert(!catenae::holds_view<bank_message>::value, "the message owns what it carries");
        const auto spec   = third_octaves<float>();
        const auto first  = table_of<3>(spec);
        const auto second = table_of<3>(spec.with_bands(spec.bands.with_q(8.0F)).with_fit(band_fit::centre));

        static filter_bank_table<float, 31, 3> kept{};
        static catenae::mailbox<bank_message>  box;
        kept = first;
        filter_bank_support::rig<bank_t> mine(bank_t(design_t::from_table(kept.sections, kept.numbers, 0)));
        box.reset();
        box.post({second, 64});
        const std::vector<float> x = filter_bank_support::noise_of<float>(200, 23);
        const std::vector<float> a = mine.run(x);
        ASSERT_TRUE(box.take([&mine](const bank_message& next) noexcept {
            kept = next.table;
            mine.stage.set_design(design_t::from_table(kept.sections, kept.numbers, next.ramp_frames));
        }));
        const std::vector<float> b = mine.run(x);
        EXPECT_EQ(mine.stage.practical_tail_frames(), second.numbers.practical_tail_frames);

        // The same frames by a bank whose two designs view two tables.
        static filter_bank_table<float, 31, 3> one{};
        static filter_bank_table<float, 31, 3> two{};
        one = first;
        two = second;
        filter_bank_support::rig<bank_t> want(bank_t(design_t::from_table(one.sections, one.numbers, 0)));
        EXPECT_EQ(differing(a, want.run(x)), 0U);
        want.stage.set_design(design_t::from_table(two.sections, two.numbers, 64));
        EXPECT_EQ(differing(b, want.run(x)), 0U);
    }

    // --- The moving form's design ----------------------------------------------------------------

    // @relation(CAT-FILTER-BANK-DESIGN-019, scope=function)
    TYPED_TEST(filter_bank_designs, TheMovingFormsDesignIsAFilterAndALength) {
        using sample                 = TypeParam;
        using ramped                 = ramped_filter_bank_design<sample, 10>;
        constexpr std::uint32_t most = std::uint32_t{1} << 24U;
        static_assert(std::is_same<typename ramped::filter_type, filter_bank_design<sample, 10>>::value, "the filter");
        static_assert(!std::is_default_constructible<ramped>::value, "no design without a length");
        const auto                           spec = octaves<sample>();
        std::array<band_section<sample>, 10> rows{};
        const auto                           filter = filter_of<sample, 10, 1>(spec, rows);
        const auto                           made   = ramped::from_spec(spec, most);
        ASSERT_TRUE(made.has_value());
        EXPECT_EQ(made->ramp_frames, most);
        EXPECT_EQ(differing(rows_of(made->filter), rows_of(filter)), 0U);
        const auto past = ramped::from_spec(spec, most + 1);
        ASSERT_FALSE(past.has_value());
        EXPECT_EQ(static_cast<int>(past.error()), out_of_range);
        auto bad       = spec;
        bad.bands.q[4] = sample(0);
        const auto why = ramped::from_spec(bad, 1);
        ASSERT_FALSE(why.has_value());
        EXPECT_EQ(static_cast<int>(why.error()), invalid) << "the filter's own status";
        const auto table = ramped::from_table(rows_of(filter), filter.numbers(), most);
        EXPECT_EQ(table.ramp_frames, most);
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(ramped::from_table(rows_of(filter), filter.numbers(), most + 1)));
        EXPECT_EQ(table.with_ramp_frames(3).ramp_frames, 3U);
        EXPECT_EQ(differing(rows_of(table.with_ramp_frames(3).filter), rows_of(filter)), 0U);
        const auto other = filter_of<sample, 10, 1>(filter_bank_spec<sample, 10>{}, rows);
        EXPECT_EQ(differing(rows_of(table.with_filter(other).filter), rows_of(other)), 0U);
        EXPECT_EQ(table.with_filter(other).ramp_frames, most);
    }

    // The refusal of a filter alone is in the constructor's body, which a trait does not read.
    //
    // @relation(CAT-FILTER-BANK-DESIGN-028, scope=function)
    TEST(filter_bank_design_limits, ATypeTraitDoesNotSeeTheLengthLeftOut) {
        using filter = filter_bank_design<float, 10>;
        static_assert(std::is_constructible<ramped_filter_bank_design<float, 10>, filter>::value
                          && std::is_constructible<filter_bank<float, 1, 10, 1, redesign::ramps>, filter>::value,
                      "the traits say it is constructible");
        SUCCEED();
    }

    // --- The latency and the tails ---------------------------------------------------------------

    /// The least and the greatest delay of a bank.
    struct delays {
        long double least = std::numeric_limits<long double>::max();
        long double most  = 0.0L;
    };

    /// The words' own delays across every band's pass band, edge to edge, by the phase's slope and at
    /// `scan` steps a band, many times as fine as the designer's.
    template <std::size_t Sections, typename S, std::size_t Bands>
    delays delays_of(const filter_bank_table<S, Bands, Sections>& made, const filter_bank_spec<S, Bands>& spec,
                     int scan) {
        delays out;
        for (std::size_t b = 0; b < Bands; ++b) {
            const auto        form  = form_of(spec.bands.centre[b], spec.bands.q[b], spec.fit);
            const long double half  = form.width / (2.0L * form.g0);
            const long double reach = std::sqrt(1.0L + half * half) + half;
            for (int i = 0; i <= scan; ++i) {
                const long double w =
                    form.g0 / reach
                    * std::pow(reach * reach, static_cast<long double>(i) / static_cast<long double>(scan));
                const long double delay = filter_bank_support::delay_of(&made.sections[b * Sections], Sections,
                                                                        std::atan(w) / filter_bank_support::pi_long);
                out.least               = std::min(out.least, delay);
                out.most                = std::max(out.most, delay);
            }
        }
        return out;
    }

    /// The stated span of a bank's delays against the words' own.
    template <std::size_t Sections, typename S, std::size_t Bands>
    void its_span_is_its_delays(const filter_bank_spec<S, Bands>& spec, double nominal, double deviation) {
        const auto        made   = table_of<Sections>(spec);
        const delays      own    = delays_of(made, spec, sized(1024, 66));
        const long double least  = own.least;
        const long double most   = own.most;
        const double      middle = static_cast<double>(made.numbers.nominal_latency);
        const double      half   = static_cast<double>(made.numbers.latency_deviation);
        std::printf("[ filter bank ] latency: %s, %lu bands of %lu: %.2f +- %.2f frames; the words' own delays %.3f to "
                    "%.3f\n",
                    name_of<S>(), count(Bands), count(Sections), middle, half, static_cast<double>(least),
                    static_cast<double>(most));
        EXPECT_NEAR(middle, nominal, nominal * 1e-4);
        EXPECT_NEAR(half, deviation, deviation * 1e-4);
        // Each end within a 2,000th of itself at these bands: the designer's scan is coarser, and two floats
        // carry it.
        EXPECT_NEAR(middle - half, static_cast<double>(least), static_cast<double>(least) / 2000.0 + 1e-3);
        EXPECT_NEAR(middle + half, static_cast<double>(most), static_cast<double>(most) / 2000.0);
    }

    // @relation(CAT-FILTER-BANK-DESIGN-020, CAT-FILTER-BANK-DESIGN-029, scope=function)
    TYPED_TEST(filter_bank_designs, TheLatencySpansTheBandsDelays) {
        using sample = TypeParam;
        its_span_is_its_delays<1>(third_octaves<sample>(), 1665.27, 1664.14);
        its_span_is_its_delays<2>(third_octaves<sample>(), 3068.59, 3065.38);
        its_span_is_its_delays<3>(third_octaves<sample>(), 5032.57, 5026.91);
        its_span_is_its_delays<4>(third_octaves<sample>(), 7232.34, 7225.05);
        its_span_is_its_delays<1>(octaves<sample>(), 354.88, 354.27);
        // The least delay of one section far under Nyquist is at the upper edge itself: an octave at 1 kHz.
        const auto one = one_band<sample>(1000.0, std::sqrt(2.0), band_fit::edges);
        its_span_is_its_delays<1>(one, 15.2272, 7.1011);
    }

    /// How far the stated greatest delay of one band is under the words' own, and the stated least over
    /// theirs, each of itself; a thousandth of a frame is none.
    template <std::size_t Sections, typename S>
    std::array<double, 2> its_scan_misses(const filter_bank_spec<S, 1>& spec, int scan) {
        const auto   made    = table_of<Sections>(spec);
        const delays own     = delays_of(made, spec, scan);
        const double nominal = static_cast<double>(made.numbers.nominal_latency);
        const double half    = static_cast<double>(made.numbers.latency_deviation);
        const double under   = static_cast<double>(own.most) - (nominal + half);
        const double over    = nominal - half - static_cast<double>(own.least);
        return {std::fabs(under) < 1e-3 ? 0.0 : under / static_cast<double>(own.most),
                std::fabs(over) < 1e-3 ? 0.0 : over / static_cast<double>(own.least)};
    }

    /// Bands at random, by either fit, of a Q from 0.4 to 4.8, each of whose ends is within a 650th.
    template <std::size_t Sections, typename S>
    void any_bands_ends_are_within_a_650th() {
        filter_bank_support::noise source(static_cast<std::uint32_t>(41 + Sections));
        const auto                 unit  = [&source] { return 0.5 * (source.next() + 1.0); };
        double                     worst = 0.0;
        for (std::size_t i = 0; i < sized<std::size_t>(200, 1); ++i) {
            const double hertz = 100.0 * std::pow(200.0, unit());
            const double q     = 0.4 * std::pow(12.0, unit());
            const auto   ends  = its_scan_misses<Sections>(
                one_band<S>(hertz, q, (i & 1U) != 0 ? band_fit::edges : band_fit::centre), sized(1024, 256));
            worst = std::max({worst, std::fabs(ends[0]), std::fabs(ends[1])});
        }
        std::printf("[ filter bank ] latency: %s, a band of %lu at random: an end off by a %.0fth of itself at most\n",
                    name_of<S>(), count(Sections), 1.0 / worst);
        EXPECT_LT(worst, 1.0 / 650.0) << Sections;
    }

    // Where a search of centres and Qs found the designer's 66 frequencies furthest from the words' own
    // ends: the greatest delay stepped over at one section to four, and the least at four.
    //
    // @relation(CAT-FILTER-BANK-DESIGN-020, scope=function)
    TYPED_TEST(filter_bank_designs, TheScanStepsOverAPeakByA650thAtMost) {
        using sample  = TypeParam;
        const auto at = [](double cycles, double q, band_fit fit) {
            return one_band<sample>(cycles * filter_bank_support::rate, q, fit);
        };
        const int  scan  = sized(2048, 256);
        const auto under = [](double got, double part) {
            EXPECT_NEAR(got * part, 1.0, sized(0.02, 0.1)) << "a " << part << "th";
            EXPECT_LT(got, 1.0 / 650.0);
        };
        under(its_scan_misses<4>(at(0.223648594, 0.9949239, band_fit::edges), scan)[0], 682.5);
        under(its_scan_misses<3>(at(0.251529082, 0.5502078, band_fit::centre), scan)[0], 1143.0);
        if constexpr (!emulated) {
            under(its_scan_misses<2>(at(0.0111782711, 1.669336, band_fit::centre), scan)[0], 2617.1);
            under(its_scan_misses<1>(at(0.485, 15.94096, band_fit::centre), scan)[0], 4106.8);
            under(its_scan_misses<4>(at(0.457654417, 0.1550068, band_fit::centre), scan)[1], 1954.8);
            any_bands_ends_are_within_a_650th<1, sample>();
            any_bands_ends_are_within_a_650th<2, sample>();
            any_bands_ends_are_within_a_650th<3, sample>();
        }
        any_bands_ends_are_within_a_650th<4, sample>();
    }

    /// The band-pass section `svf_design` makes of a section's corner and Q, whose tails a band's are the
    /// sum of.
    template <typename S>
    catenae::svf_design<S, 1> as_svf(const band_section<S>& s) {
        catenae::svf_spec<S> spec{};
        spec.response   = catenae::svf_response::bandpass;
        spec.frequency  = static_cast<S>(std::atan(static_cast<double>(s.g)) / filter_bank_support::pi);
        spec.q          = S(1) / s.k;
        const auto made = catenae::svf_design<S, 1>::from_spec(spec);
        EXPECT_TRUE(made.has_value());
        return *made;
    }

    template <std::size_t Sections, typename S, std::size_t Bands>
    void its_tails_are_the_slowest_bands(const filter_bank_spec<S, Bands>& spec) {
        const auto made      = table_of<Sections>(spec);
        double     exact     = 0.0;
        double     practical = 0.0;
        for (std::size_t b = 0; b < Bands; ++b) {
            double mine     = 0.0;
            double mine_120 = 0.0;
            for (std::size_t s = 0; s < Sections; ++s) {
                const auto one = as_svf(made.sections[b * Sections + s]);
                mine += static_cast<double>(one.tail_frames());
                mine_120 += static_cast<double>(one.practical_tail_frames());
            }
            exact     = std::max(exact, mine);
            practical = std::max(practical, mine_120);
        }
        std::printf("[ filter bank ] tail: %s, %lu bands of %lu: %lu frames, practical %lu, the residue %.3g\n",
                    name_of<S>(), count(Bands), count(Sections), count(made.numbers.tail_frames),
                    count(made.numbers.practical_tail_frames),
                    filter_bank_support::residue_of(made.numbers.flush_residue));
        // The corner back from a rounded tangent is a few last bits from the designer's.
        EXPECT_NEAR(static_cast<double>(made.numbers.tail_frames), exact, exact * 2e-6 + 2.0);
        EXPECT_NEAR(static_cast<double>(made.numbers.practical_tail_frames), practical, practical * 2e-6 + 2.0);
        if (is_float<S>) {
            EXPECT_GT(made.numbers.flush_residue, std::numeric_limits<float>::min());
            EXPECT_LT(made.numbers.flush_residue, 1e-24F);
        }
        else {
            EXPECT_EQ(catenae::detail::residue_bits(made.numbers.flush_residue), 1U) << "float's smallest";
        }
    }

    // @relation(CAT-FILTER-BANK-DESIGN-021, scope=function)
    TYPED_TEST(filter_bank_designs, TheTailsAreTheSlowestBands) {
        using sample = TypeParam;
        its_tails_are_the_slowest_bands<1>(third_octaves<sample>());
        its_tails_are_the_slowest_bands<2>(third_octaves<sample>());
        its_tails_are_the_slowest_bands<3>(third_octaves<sample>());
        its_tails_are_the_slowest_bands<4>(third_octaves<sample>());
        its_tails_are_the_slowest_bands<2>(vocoder<sample>());
    }

    /// The sum of the magnitudes of what a section of these words gives of one frame of 1, in double: the
    /// most it makes of an input within 1, met by one of the signs of its response.
    double most_of(const band_section<float>& s) {
        const double g  = static_cast<double>(s.g);
        const double k  = static_cast<double>(s.k);
        const double a1 = 1.0 / (1.0 + g * (g + k));
        // The response is read a turn or so at a time, so that a zero it crosses ends nothing.
        const auto turn    = static_cast<std::size_t>(4.0 / g) + 4;
        double     u       = 0.0;
        double     v       = 0.0;
        double     x       = 1.0;
        double     sum     = 0.0;
        double     largest = 0.0;
        double     lately  = 0.0;
        for (std::size_t n = 0;; ++n) {
            const double band = a1 * (u + g * (x - v));
            const double low  = v + g * band;
            u                 = 2.0 * band - u;
            v                 = 2.0 * low - v;
            x                 = 0.0;
            sum += std::fabs(band);
            largest = std::max(largest, std::fabs(band));
            lately  = std::max(lately, std::fabs(band));
            if (n % turn == turn - 1) {
                if (lately < 1e-7 * largest) {
                    return sum * static_cast<double>(s.m1);
                }
                lately = 0.0;
            }
        }
    }

    /// The residue of a bank worked again from its words: each section's own, as `svf_design` states it,
    /// carried through what every later section of its band makes of it at the most, the largest band's.
    /// The stated one is no less, and is it at one section, whose residue goes through nothing.
    template <std::size_t Sections, std::size_t Bands>
    void its_residue_holds_the_cascades(const filter_bank_spec<float, Bands>& spec, double stated_at) {
        const auto made = table_of<Sections>(spec);
        double     held = 0.0;
        for (std::size_t b = 0; b < Bands; ++b) {
            double mine = 0.0;
            for (std::size_t s = 0; s < Sections; ++s) {
                const band_section<float>& words = made.sections[b * Sections + s];
                mine                             = mine * most_of(words)
                       + static_cast<double>(as_svf(words).flush_residue()) * static_cast<double>(words.m1);
            }
            held = std::max(held, mine);
        }
        const double stated = static_cast<double>(made.numbers.flush_residue);
        std::printf("[ filter bank ] residue: %lu bands of %lu: %.3g stated, %.3f of what the words hold\n",
                    count(Bands), count(Sections), stated, stated / held);
        EXPECT_GE(stated, held * (1.0 - 1e-5)) << Sections;
        if (Sections == 1) {
            EXPECT_LE(stated, held * (1.0 + 1e-5));
        }
        EXPECT_NEAR(stated / stated_at, 1.0, 0.03) << Sections;
        // The largest band's, whichever place in the list it has.
        filter_bank_spec<float, Bands> turned = spec;
        std::reverse(turned.bands.centre.begin(), turned.bands.centre.end());
        std::reverse(turned.bands.q.begin(), turned.bands.q.end());
        EXPECT_EQ(bits_of(table_of<Sections>(turned).numbers.flush_residue), bits_of(made.numbers.flush_residue));
    }

    // @relation(CAT-FILTER-BANK-DESIGN-021, scope=function)
    TEST(filter_bank_design_residue, HoldsWhatEverySectionLeavesThroughTheOnesAfterIt) {
        its_residue_holds_the_cascades<1>(octaves<float>(), 1.42e-34);
        its_residue_holds_the_cascades<2>(octaves<float>(), 2.45e-32);
        if constexpr (!emulated) {
            its_residue_holds_the_cascades<3>(octaves<float>(), 5.77e-30);
            its_residue_holds_the_cascades<4>(octaves<float>(), 1.128e-27);
            its_residue_holds_the_cascades<1>(third_octaves<float>(), 1.74e-34);
            its_residue_holds_the_cascades<2>(third_octaves<float>(), 6.13e-32);
            its_residue_holds_the_cascades<3>(third_octaves<float>(), 2.99e-29);
            its_residue_holds_the_cascades<4>(third_octaves<float>(), 1.203e-26);
            its_residue_holds_the_cascades<2>(vocoder<float>(), 2.99e-32);
        }
    }

    // A tail past 32 bits is stated as no end. No spec makes one: float's longest is a table's own.
    //
    // @relation(CAT-FILTER-BANK-DESIGN-021, scope=function)
    TEST(filter_bank_design_table, ATailPast32BitsHasNoEnd) {
        const auto good     = table_of<1>(octaves<float>());
        auto       numbers  = good.numbers;
        numbers.tail_frames = std::numeric_limits<std::uint32_t>::max();
        const auto design   = filter_bank_design<float, 10>::from_table(good.sections, numbers);
        EXPECT_EQ(design.tail_frames(), std::numeric_limits<std::size_t>::max());
        EXPECT_EQ(design.practical_tail_frames(), good.numbers.practical_tail_frames);
        numbers.tail_frames -= 1;
        EXPECT_EQ((filter_bank_design<float, 10>::from_table(good.sections, numbers).tail_frames()),
                  static_cast<std::size_t>(numbers.tail_frames));
    }

    // --- Limits ----------------------------------------------------------------------------------

    // Near Nyquist a band by its edges peaks off its centre, and its lower skirt falls less than the
    // analogue filter's.
    //
    // @relation(CAT-FILTER-BANK-DESIGN-025, scope=function)
    TYPED_TEST(filter_bank_designs, TheTopBandNearNyquist) {
        using sample    = TypeParam;
        const auto spec = third_octaves<sample>();
        const auto at   = [&](auto sections, std::size_t b) -> double {
            const auto made = table_of<sections.value>(spec);
            return decibels(std::abs(response_of(&made.sections[30 * sections.value], sections.value,
                                                   static_cast<long double>(spec.bands.centre[b]))));
        };
        const auto short_of = [&](auto sections) -> double {
            // The analogue band-pass between the same two edges, no tangent in it.
            const auto        edge = edges_of(spec.bands.centre[30], spec.bands.q[30]);
            const long double f    = static_cast<long double>(spec.bands.centre[29]);
            const long double w    = (f * f - edge[0] * edge[1]) / ((edge[1] - edge[0]) * f);
            const double      analogue =
                decibels(1.0L / std::sqrt(1.0L + std::pow(w * w, static_cast<long double>(sections.value))));
            return at(sections, 29) - analogue;
        };
        const std::integral_constant<std::size_t, 1> one;
        const std::integral_constant<std::size_t, 2> two;
        const std::integral_constant<std::size_t, 3> three;
        std::printf("[ filter bank ] nyquist: %s, the 20 kHz band at 48 kHz: %+.4f dB at its centre at one section; at "
                    "16 kHz %.2f, %.2f and %.2f dB short of the analogue filter\n",
                    name_of<sample>(), at(one, 30), short_of(one), short_of(two), short_of(three));
        EXPECT_NEAR(at(one, 30), -0.4153, 5e-4);
        EXPECT_NEAR(short_of(one), 1.60, 0.01);
        EXPECT_NEAR(short_of(two), 3.83, 0.01);
        EXPECT_NEAR(short_of(three), 6.12, 0.01);
    }

    // @relation(CAT-FILTER-BANK-DESIGN-026, scope=function)
    TYPED_TEST(filter_bank_designs, AQByTheCentreIsInTheTangentsDomain) {
        using sample    = TypeParam;
        const auto wide = [](double hertz) -> double {
            const auto        made  = table_of<1>(one_band<sample>(hertz, 20.0, band_fit::centre));
            const long double peak  = static_cast<long double>(hertz) / 48000.0L;
            const long double low   = half_power_at(made.sections.data(), 1, peak * 0.5L, peak);
            const long double high  = half_power_at(made.sections.data(), 1, peak, 0.4999L);
            const double      ratio = static_cast<double>(peak / (high - low));
            std::printf("[ filter bank ] centre: %s, a Q of 20 at %.0f Hz is a centre over width of %.3f\n",
                        name_of<sample>(), hertz, ratio);
            return ratio;
        };
        EXPECT_NEAR(wide(12000.0), 31.422, 2e-3);
        EXPECT_NEAR(wide(100.0), 20.0, 5e-3);
    }

    // A band's edges are even in ratio about its own centre, and `band_edges()`, the list's, are the
    // means of neighbouring centres: one thing where the centres are evenly spaced, two elsewhere.
    //
    // @relation(CAT-FILTER-BANK-DESIGN-030, scope=function)
    TYPED_TEST(filter_bank_designs, AnUnevenListsBandsDoNotMeet) {
        using sample                      = TypeParam;
        const std::array<sample, 4> hertz = {sample(100), sample(200), sample(1000), sample(4000)};
        const auto                  list  = catenae::at_rate<sample>(*catenae::explicit_bands(hertz), 48000);
        ASSERT_TRUE(list.has_value());
        const auto   theirs = catenae::band_edges(*list);
        const auto   own    = edges_of(list->centre[1], list->q[1]);
        const auto   made   = table_of<2>(filter_bank_spec<sample, 4>{*list, band_fit::edges});
        const double near   = is_float<sample> ? 0.02 : 0.006;
        EXPECT_NEAR(static_cast<double>(theirs[1]) * 48000.0, 141.42, near);
        EXPECT_NEAR(static_cast<double>(theirs[2]) * 48000.0, 447.21, near);
        EXPECT_NEAR(static_cast<double>(own[0]) * 48000.0, 98.85, near);
        EXPECT_NEAR(static_cast<double>(own[1]) * 48000.0, 404.64, near);
        EXPECT_NEAR(static_cast<double>(own[1] - own[0]), static_cast<double>(theirs[2] - theirs[1]), 1e-8)
            << "as wide as the list has it";
        for (const long double edge : own) {
            EXPECT_NEAR(decibels(std::abs(response_of(&made.sections[2], 2, edge))), -3.0103, 1e-3);
        }
    }

    // explicit_bands() refuses a list that does not ascend, and a bank asks nothing of the order.
    //
    // @relation(CAT-FILTER-BANK-DESIGN-001, scope=function)
    TYPED_TEST(filter_bank_designs, TwoBandsOfOneCentreAreMade) {
        using sample                      = TypeParam;
        const std::array<sample, 4> twice = {sample(0.45), sample(0.2), sample(0.45), sample(0.1)};
        EXPECT_FALSE(catenae::explicit_bands(twice).has_value());
        filter_bank_spec<sample, 4> spec{};
        spec.bands.centre = twice;
        spec.bands.q      = {sample(20), sample(20), sample(20), sample(20)};
        const auto made   = table_of<2>(spec.with_fit(band_fit::centre));
        EXPECT_EQ(differing(made.sections[0], made.sections[4]), 0U);
        EXPECT_EQ(differing(made.sections[1], made.sections[5]), 0U);
        EXPECT_GT(differing(made.sections[0], made.sections[2]), 0U);
    }

} // namespace
