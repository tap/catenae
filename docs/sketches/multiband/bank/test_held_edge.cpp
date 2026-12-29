// Copyright 2026 Timothy Place

/// @file test_held_edge.cpp
/// @brief The held edge: read by its edges, a band whose upper edge would pass 0.49 of the rate has
/// it there. Which bands it reaches and which it leaves, where a held band's edges, centre and peak
/// are, and how low it reads on pink noise, by the integral of its response and by the meter.
///
/// Throwaway (docs/sketches/multiband). A line that opens "[ bank ]" is a number bank/README.md
/// quotes.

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

#include "bank_support.h"
#include "catenae/pink_noise.h"
#include "sketch/band_meter.h"
#include "sketch/filter_bank.h"

namespace {

    using bank_test::count;
    using bank_test::name_of;
    using bank_test::plain;
    using bank_test::power_db;
    using sketch::band_fit;

    // As test_filter_bank.cpp's: a measurement that would take minutes under an emulator.
#if defined(__arm__)
#define BANK_HOSTED_TEST(suite, name) [[maybe_unused]] void hosted_##suite##_##name()
#else
#define BANK_HOSTED_TEST(suite, name) TEST(suite, name)
#endif

    template <typename S>
    class held_edges_in : public ::testing::Test {};
    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(held_edges_in, formats, );

    /// Either of the two lists, at `rate`.
    template <typename S, std::size_t Bands>
    sketch::filter_bank_spec<S, Bands> list_of(S rate) {
        if constexpr (Bands == 31) {
            return {bank_test::third_octaves<S>(rate), band_fit::edges};
        }
        else {
            return {bank_test::octaves<S>(rate), band_fit::edges};
        }
    }

    template <std::size_t Bands>
    const char* title_of() {
        return Bands == 31 ? "31 third-octave" : "10 octave";
    }

    /// The -3 dB frequency of a held band's words between `low` and `high`, one side of its peak, by
    /// bisection in long double.
    template <typename S>
    long double half_power_at(const sketch::band_section<S>* words, std::size_t sections, long double low,
                              long double high) {
        const auto power  = [&](long double f) { return std::norm(bank_test::words_response(words, sections, f)); };
        const bool rising = power(low) < power(high);
        for (int i = 0; i < 80; ++i) {
            const long double middle                        = (low + high) / 2;
            ((power(middle) < 0.5L) == rising ? low : high) = middle;
        }
        return (low + high) / 2;
    }

    /// What a band's words pass of pink noise, against the power pink noise has in the band's own width
    /// as the list asks it, below Nyquist or not: the integral of the power gain over the logarithm of
    /// frequency, to 0.5, over the logarithm of the asked edges' ratio.
    template <typename S>
    long double pink_through(const sketch::band_section<S>* words, std::size_t sections, S centre, S q) {
        const long double c     = static_cast<long double>(centre);
        const long double h     = 1.0L / (2.0L * static_cast<long double>(q));
        const long double asked = 2.0L * std::log(std::sqrt(1.0L + h * h) + h);
        // From six octaves under the centre, below which a band of one section passes 0.01 dB's worth, a
        // midpoint rule in the logarithm.
        const long double bottom = std::log(c / 1024.0L);
        const long double top    = std::log(0.5L);
        const int         steps  = 40000;
        const long double each   = (top - bottom) / static_cast<long double>(steps);
        long double       sum    = 0;
        for (int i = 0; i < steps; ++i) {
            const long double f = std::exp(bottom + (static_cast<long double>(i) + 0.5L) * each);
            sum += std::norm(bank_test::words_response(words, sections, f));
        }
        return sum * each / asked;
    }

    // --- Which bands, and where they stand ----------------------------------------------------------

    template <typename S, std::size_t Bands, std::size_t Sections>
    void a_list_at_44_1_khz() {
        using table_t   = sketch::filter_bank_table<S, Bands, Sections>;
        const S    rate = S(44100);
        const auto spec = list_of<S, Bands>(rate);
        const auto made = table_t::from_spec(spec);
        ASSERT_TRUE(made.has_value());
        EXPECT_EQ(table_t::refused_band(spec), Bands) << "no band is refused";
        for (std::size_t b = 0; b < Bands; ++b) {
            EXPECT_EQ(bank_test::is_held(spec.bands.centre[b], spec.bands.q[b]), b + 1 == Bands) << b;
        }
        // The bands under it are the list's: a bank of them alone has their words bit for bit.
        sketch::filter_bank_spec<S, Bands - 1> under{};
        std::copy_n(spec.bands.centre.begin(), Bands - 1, under.bands.centre.begin());
        std::copy_n(spec.bands.q.begin(), Bands - 1, under.bands.q.begin());
        const auto rest = sketch::filter_bank_table<S, Bands - 1, Sections>::from_spec(under);
        ASSERT_TRUE(rest.has_value());
        EXPECT_EQ(std::memcmp(rest->sections.data(), made->sections.data(), sizeof(rest->sections)), 0);

        // The held band is a Butterworth band-pass between its lower edge and 0.49.
        const std::size_t last  = Bands - 1;
        const S           c     = spec.bands.centre[last];
        const S           q     = spec.bands.q[last];
        const auto* const words = &made->sections[last * Sections];
        const auto        edges = bank_test::edges_of(c, q);
        const auto        form  = bank_test::form_of(c, q, band_fit::edges);
        const long double peak  = std::atan(form.g0) / bank_test::k_pi;
        const auto        gain  = [&](long double f) {
            return bank_test::db(std::abs(bank_test::words_response(words, Sections, f)));
        };
        const long double low  = half_power_at(words, Sections, edges[0] * 0.8L, peak);
        const long double high = half_power_at(words, Sections, peak, 0.4999L);
        const long double off  = sizeof(S) == 4 ? 2e-5L : 1e-9L;
        EXPECT_NEAR(plain(low), plain(edges[0]), plain(off));
        EXPECT_NEAR(plain(high), 0.49, plain(off));
        EXPECT_NEAR(plain(gain(peak)), 0.0, sizeof(S) == 4 ? 1e-4 : 1e-9);
        const long double r     = static_cast<long double>(rate);
        const long double h     = 1.0L / (2.0L * static_cast<long double>(q));
        const long double asked = static_cast<long double>(c) * 2.0L * h;
        std::printf("[ bank ] held: %s, the %s bands at 44100 Hz, %lu section(s): the band of centre %.0f Hz and Q "
                    "%.4f, edges asked %.0f and %.0f Hz, is -3 dB at %.0f and %.0f: %.0f Hz wide of %.0f, a Q of "
                    "%.4f, its peak at %.0f Hz and %+.2f dB at its centre\n",
                    name_of<S>(), title_of<Bands>(), count(Sections), plain(static_cast<long double>(c) * r),
                    static_cast<double>(q), plain(edges[0] * r),
                    plain(static_cast<long double>(c) * (std::sqrt(1.0L + h * h) + h) * r), plain(low * r),
                    plain(high * r), plain((high - low) * r), plain(asked * r),
                    plain(std::sqrt(low * high) / (high - low)), plain(peak * r),
                    plain(gain(static_cast<long double>(c))));

        // How low it reads on pink noise, beside the band under it, which stands where it was asked.
        const long double own = power_db(pink_through(words, Sections, c, q));
        const long double below =
            power_db(pink_through(&made->sections[(last - 1) * Sections], Sections, spec.bands.centre[last - 1], q));
        const long double middle = power_db(pink_through(&made->sections[(Bands / 2) * Sections], Sections,
                                                         spec.bands.centre[Bands / 2], spec.bands.q[Bands / 2]));
        std::printf("[ bank ] held: %s, the %s bands at 44100 Hz, %lu section(s): on pink noise the held band reads "
                    "%+.2f dB of the power in the width asked, the band under it %+.2f and the middle one %+.2f, so "
                    "the held band reads %.2f dB low beside the middle one\n",
                    name_of<S>(), title_of<Bands>(), count(Sections), plain(own), plain(below), plain(middle),
                    plain(middle - own));
        EXPECT_LT(own, middle);
        EXPECT_LT(middle - own, 1.2L);
    }

    TYPED_TEST(held_edges_in, both_lists_are_designed_at_44_1_khz) {
        using S = TypeParam;
        a_list_at_44_1_khz<S, 31, 1>();
        a_list_at_44_1_khz<S, 31, 2>();
        a_list_at_44_1_khz<S, 31, 3>();
        a_list_at_44_1_khz<S, 10, 1>();
        a_list_at_44_1_khz<S, 10, 2>();
        a_list_at_44_1_khz<S, 10, 3>();
    }

    TYPED_TEST(held_edges_in, no_band_of_either_list_is_held_at_48_khz) {
        using S         = TypeParam;
        long double top = 0;
        const auto  see = [&](const auto& spec) {
            for (std::size_t b = 0; b < spec.bands.centre.size(); ++b) {
                EXPECT_FALSE(bank_test::is_held(spec.bands.centre[b], spec.bands.q[b])) << b;
                top = std::max(top, bank_test::edges_of(spec.bands.centre[b], spec.bands.q[b])[1]);
            }
        };
        see(list_of<S, 31>(S(48000)));
        see(list_of<S, 10>(S(48000)));
        std::printf("[ bank ] held: %s: at 48000 Hz no band of either list is held; the highest edge asked is %.4f of "
                    "the rate\n",
                    name_of<S>(), plain(top));
    }

    TYPED_TEST(held_edges_in, any_band_by_its_edges_is_held_and_none_whose_centre_is_past_the_edge) {
        using S         = TypeParam;
        using table_t   = sketch::filter_bank_table<S, 4, 1>;
        const S    held = sketch::filter_bank_highest_edge<S>;
        const auto q_of = [&](S low, S high) { return std::sqrt(low * high) / (high - low); };
        static_assert(sketch::filter_bank_highest_edge<S> < catenae::svf_max_frequency<S>,
                      "a frequency the format has");
        // Bands of a list of its own: the second and the third would both pass 0.49, whatever stands
        // after them, and overlap; the last stands under it.
        sketch::filter_bank_spec<S, 4> spec{};
        spec.bands.centre = {S(0.01), S(0.3), S(0.35), S(0.4)};
        spec.bands.q      = {S(1), S(0.5), S(0.7), S(4)};
        const auto made   = table_t::from_spec(spec);
        ASSERT_TRUE(made.has_value());
        for (std::size_t b = 0; b < 4; ++b) {
            const auto form = bank_test::form_of(spec.bands.centre[b], spec.bands.q[b], band_fit::edges);
            EXPECT_EQ(bank_test::is_held(spec.bands.centre[b], spec.bands.q[b]), b == 1 || b == 2) << b;
            EXPECT_NEAR(static_cast<double>(made->sections[b].g), plain(form.g0), sizeof(S) == 4 ? 2e-5 : 1e-13) << b;
            EXPECT_NEAR(static_cast<double>(made->sections[b].k), plain(form.width / form.g0),
                        sizeof(S) == 4 ? 2e-5 : 1e-13)
                << b;
        }
        // An edge between 0.49 and the format's highest frequency is held too, and one under 0.49 is not.
        spec.bands.centre[3] = std::sqrt(S(0.4) * S(0.495));
        spec.bands.q[3]      = q_of(S(0.4), S(0.495));
        const auto between   = table_t::from_spec(spec);
        ASSERT_TRUE(between.has_value());
        const auto form = bank_test::form_of(spec.bands.centre[3], spec.bands.q[3], band_fit::edges);
        EXPECT_TRUE(bank_test::is_held(spec.bands.centre[3], spec.bands.q[3]));
        EXPECT_NEAR(static_cast<double>(between->sections[3].g), plain(form.g0), sizeof(S) == 4 ? 2e-5 : 1e-13);
        // The centre at the held edge, and past it: refused, whichever band it is. Under it: made,
        // while what is left of the band is no narrower than a section holds.
        for (const S centre : {held, std::nextafter(held, S(1)), S(0.4995)}) {
            sketch::filter_bank_spec<S, 4> at = spec;
            at.bands.centre[3]                = centre;
            const auto refused                = table_t::from_spec(at);
            ASSERT_FALSE(refused.has_value());
            EXPECT_EQ(static_cast<int>(refused.error()), static_cast<int>(catenae::status::out_of_range));
            EXPECT_EQ(table_t::refused_band(at), 3u);
        }
        sketch::filter_bank_spec<S, 4> just = spec;
        just.bands.centre[3]                = std::nextafter(held, S(0));
        just.bands.q[3]                     = S(4);
        EXPECT_TRUE(table_t::from_spec(just).has_value());
        just.bands.q[3] = S(100);
        // Its lower edge is a two-hundredth under its centre: warped, so near Nyquist, that is no narrow
        // band.
        EXPECT_TRUE(table_t::from_spec(just).has_value());
        // By its centre nothing is held: the words are the centre's own and the Q's, whatever the edges.
        const auto by_centre = table_t::from_spec(spec.with_fit(band_fit::centre));
        ASSERT_TRUE(by_centre.has_value());
        for (std::size_t b = 0; b < 4; ++b) {
            const auto own = bank_test::form_of(spec.bands.centre[b], spec.bands.q[b], band_fit::centre);
            EXPECT_NEAR(static_cast<double>(by_centre->sections[b].g), plain(own.g0), plain(own.g0) * 1e-6) << b;
            EXPECT_EQ(bank_test::bits_of(by_centre->sections[b].k), bank_test::bits_of(S(1) / spec.bands.q[b])) << b;
        }
        std::printf("[ bank ] held: %s: of four bands of Q 1, 0.5, 0.7 and 4 at 0.01, 0.3, 0.35 and 0.4 of the rate "
                    "the second and the third are held; a centre at 0.49 or past it is refused; read by their centres "
                    "none is held\n",
                    name_of<S>());
    }

    TYPED_TEST(held_edges_in, a_centre_past_the_edge_is_refused_however_sharp_its_band) {
        // A band whose centre is at or past 0.49 of the rate and whose edges are both under the format's
        // highest frequency could be designed where the list puts it, and was before an edge was held: a
        // band has nothing left under a held edge, whatever its Q. By its centre it is made.
        using S                                           = TypeParam;
        using table_t                                     = sketch::filter_bank_table<S, 1, 1>;
        const std::array<std::array<S, 2>, 3> sharp_bands = {
            {{S(0.490245), S(87.7)}, {S(0.491018), S(55.5)}, {S(0.4925), S(100)}}};
        for (const auto& band : sharp_bands) {
            const S h    = S(1) / (S(2) * band[1]);
            const S root = std::sqrt(S(1) + h * h);
            const S low  = band[0] * (root - h);
            const S high = band[0] * (root + h);
            ASSERT_LT(high, catenae::svf_max_frequency<S>);
            // The two edges, by the tangent, are a band the kernel takes: a damping of 1/100 to 16.
            const S t1 = static_cast<S>(std::tan(bank_test::k_pi * static_cast<long double>(low)));
            const S t2 = static_cast<S>(std::tan(bank_test::k_pi * static_cast<long double>(high)));
            const S d  = (t2 - t1) / std::sqrt(t1 * t2);
            EXPECT_TRUE(sketch::two_pole_accepted(std::sqrt(t1 * t2), d));
            sketch::filter_bank_spec<S, 1> spec{{{band[0]}, {band[1]}}, band_fit::edges};
            const auto                     made = table_t::from_spec(spec);
            ASSERT_FALSE(made.has_value());
            EXPECT_EQ(static_cast<int>(made.error()), static_cast<int>(catenae::status::out_of_range));
            EXPECT_EQ(table_t::refused_band(spec), 0u);
            EXPECT_TRUE(table_t::from_spec(spec.with_fit(band_fit::centre)).has_value());
            std::printf("[ bank ] held: %s: a band of Q %.1f at %.6f of the rate, its edges asked %.6f and %.6f, is "
                        "refused; between those edges it would be a damping of %.4f\n",
                        name_of<S>(), static_cast<double>(band[1]), static_cast<double>(band[0]),
                        static_cast<double>(low), static_cast<double>(high), static_cast<double>(d));
        }
    }

    // --- What the meter reads -----------------------------------------------------------------------

    BANK_HOSTED_TEST(held_edge, the_meter_reads_the_held_band_low_on_pink_noise) {
        // 120 s of catenae's pink noise through the meter of each list at 44.1 kHz.
        using pink_t    = catenae::pink_noise<double, 1>;
        const auto pink = pink_t::from_spec(catenae::pink_noise_spec{});
        ASSERT_TRUE(pink.has_value());
        const std::size_t   frames = 44100 * 120;
        std::vector<double> x(frames, 0.0);
        pink_t::state       ps{};
        pink->reset(ps);
        pink->generate(ps, x);
        const auto over = [&](auto bands_tag, auto sections_tag) {
            constexpr std::size_t bands    = decltype(bands_tag)::value;
            constexpr std::size_t sections = decltype(sections_tag)::value;
            using meter_t                  = sketch::band_meter<double, 1, bands, sections, 480>;
            static bank_test::rows_of<double, bands, sections> rows{};
            const auto                                         meter = bank_test::made_of<meter_t>(
                typename meter_t::design_type::spec_type{list_of<double, bands>(44100.0), 44100.0}, rows);
            ASSERT_TRUE(meter.has_value());
            typename meter_t::state        st{};
            std::array<long double, bands> sum{};
            for (std::size_t at = 0; at + 480 <= frames; at += 480) {
                meter->analyze(st, catenae::span<const double>(x.data() + at, 480));
                if (at >= 44100u * 5u) {
                    for (std::size_t b = 0; b < bands; ++b) {
                        sum[b] += static_cast<long double>(meter->result(st)[b]);
                    }
                }
            }
            const long double low = power_db(sum[bands / 2] / sum[bands - 1]);
            std::printf("[ bank ] held: the meter of the %s bands at 44100 Hz, %lu section(s), 120 s of pink noise: "
                        "the held band reads %.2f dB low beside the middle one\n",
                        title_of<bands>(), count(sections), plain(low));
            EXPECT_GT(low, 0.0L);
            EXPECT_LT(low, 1.4L);
        };
        over(std::integral_constant<std::size_t, 31>{}, std::integral_constant<std::size_t, 1>{});
        over(std::integral_constant<std::size_t, 31>{}, std::integral_constant<std::size_t, 3>{});
        over(std::integral_constant<std::size_t, 10>{}, std::integral_constant<std::size_t, 1>{});
        over(std::integral_constant<std::size_t, 10>{}, std::integral_constant<std::size_t, 3>{});
    }

} // namespace
