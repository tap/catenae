// Copyright 2026 Timothy Place

/// @file test_filter_bank.cpp
/// @brief `sketch::filter_bank`: the stage contract through catenae's generic harness, each band's
/// response against the Butterworth band-pass's closed form, a band against `catenae::svf` of the
/// same words, a design that steps, what the designer refuses and which band, and the latency and
/// the tails against the output.
///
/// Throwaway (docs/sketches/multiband). A line that opens "[ bank ]" is a number bank/README.md
/// quotes.

#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "bank_support.h"
#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/mailbox.h"
#include "catenae/svf.h"
#include "catenae/svf_design.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "sketch/filter_bank.h"

namespace {

    using bank_test::count;
    using bank_test::name_of;
    using bank_test::plain;
    using sketch::band_fit;

    /// Whether this image runs on a board under an emulator, where the long measurements are cut.
#if defined(__arm__)
    constexpr bool k_board = true;
#else
    constexpr bool k_board = false;
#endif

    /// A test that is compiled on a host alone: its measurement holds megabytes, or runs for
    /// minutes under an emulator. catenae's battery on a board takes a skipped test as a failed one,
    /// so such a test is not there at all.
#if defined(__arm__)
#define BANK_HOSTED_TEST(suite, name) [[maybe_unused]] void hosted_##suite##_##name()
#else
#define BANK_HOSTED_TEST(suite, name) TEST(suite, name)
#endif

    enum class list { octave, third, vocoder };

    /// One bank the battery runs: a format, a channel count, a list and a count of sections.
    template <typename S, std::size_t Ch, list L, std::size_t Sections>
    struct config {
        using sample                         = S;
        static constexpr std::size_t bands   = L == list::octave ? 10 : (L == list::third ? 31 : 24);
        static constexpr std::size_t section = Sections;
        using bank_t                         = sketch::filter_bank<S, Ch, bands, Sections>;
        using spec_t                         = sketch::filter_bank_spec<S, bands>;
        using rows_t                         = bank_test::rows_of<S, bands, Sections>;

        static spec_t spec(S rate) {
            if constexpr (L == list::octave) {
                return {bank_test::octaves<S>(rate), band_fit::edges};
            }
            else if constexpr (L == list::third) {
                return {bank_test::third_octaves<S>(rate), band_fit::edges};
            }
            else {
                return {bank_test::vocoder_bands<S>(rate), band_fit::centre};
            }
        }

        static const char* name() {
            return L == list::octave ? "10 octave" : (L == list::third ? "31 third-octave" : "24 of Q 20");
        }
    };

    template <typename Config>
    class banks : public ::testing::Test {};

    using configs = ::testing::Types<
        config<float, 1, list::octave, 1>, config<float, 2, list::octave, 2>, config<float, 1, list::third, 1>,
        config<float, 2, list::third, 3>, config<float, 2, list::vocoder, 1>, config<float, 1, list::vocoder, 2>,
        config<double, 1, list::octave, 1>, config<double, 2, list::octave, 2>, config<double, 1, list::third, 1>,
        config<double, 2, list::third, 3>, config<double, 2, list::vocoder, 1>, config<double, 1, list::vocoder, 2>>;
    TYPED_TEST_SUITE(banks, configs, );

    // --- The contract -------------------------------------------------------------------------------

    TYPED_TEST(banks, the_stage_contract_holds) {
        using bank_t = typename TypeParam::bank_t;
        using S      = typename TypeParam::sample;
        using traits = catenae::stage_traits<bank_t>;
        static_assert(traits::opted_in, "a stage");
        static_assert(traits::is_frame_synchronous && !traits::is_in_place && traits::rests_at_zero,
                      "1:1, out of place, at rest at zero");
        static_assert(!traits::has_exact_latency, "a recursion's latency is not exact");
        static_assert(std::is_same<typename bank_t::workspace, catenae::no_workspace>::value, "no workspace");
        static_assert(sizeof(bank_t) <= catenae::max_configuration_bytes, "within a stage's bytes");
        static_assert(std::is_trivially_copyable<bank_t>::value, "a constant");
        static_assert(catenae::holds_view<bank_t>::value != bank_t::design_type::holds_by_value,
                      "a design that views says so, and so does its bank");
        static_assert(sizeof(typename bank_t::state)
                          == 2 * sizeof(S) * TypeParam::bands * TypeParam::section * bank_t::input_port::channels,
                      "the state is the sections' memory alone");
        typename TypeParam::rows_t rows{};
        const auto                 bank = bank_test::made_of<bank_t>(TypeParam::spec(S(48000)), rows);
        ASSERT_TRUE(bank.has_value());
        // The harness's own counts of frames on a host; fewer on a board, where the harness's buffers
        // of 62 channels in double would pass the M55's 2 MB.
        EXPECT_TRUE(catenae_test::reset_ignores_storage(*bank, k_board ? 400 : 1000));
        EXPECT_TRUE(catenae_test::counts_are_exact(*bank, k_board ? 400 : 2000));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(*bank, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(*bank, k_board ? 400 : 1500));
        std::printf("[ bank ] contract: %s, %s, %lu channel(s), %lu section(s): the harness's four checks pass; "
                    "configuration %lu bytes, %s\n",
                    TypeParam::name(), name_of<S>(), count(bank_t::input_port::channels), count(TypeParam::section),
                    count(sizeof(bank_t)), bank_t::design_type::holds_by_value ? "by value" : "a view");
    }

    TEST(bank, in_a_chain_its_output_port_is_bands_times_channels) {
        using bank_t = sketch::filter_bank<float, 2, 10>;
        static_assert(std::is_same<bank_t::output_port, catenae::port<float, 20>>::value, "band b's channel c");
        const auto bank = bank_t::from_spec({bank_test::octaves<float>(48000.0f), band_fit::edges});
        ASSERT_TRUE(bank.has_value());
        const auto path = catenae::gain<float, 2>{0.5f, 0} | *bank;
        using path_t    = decltype(path);
        static_assert(std::is_same<path_t::output_port, catenae::port<float, 20>>::value, "the chain's output");
        auto memory = std::make_unique<catenae::memory_of<path_t>>();
        path.reset(memory->state);
        const std::vector<float> in = bank_test::noise<float>(2 * 256, 3);
        std::vector<float>       out(20 * 256);
        ASSERT_EQ(path.process(*memory, catenae::span<const float>(in), catenae::span<float>(out)), 256u);
        // The stage alone over the halved input.
        std::vector<float> halved(in.size());
        for (std::size_t i = 0; i < in.size(); ++i) {
            halved[i] = in[i] * 0.5f;
        }
        std::vector<float>    alone(out.size());
        bank_t::state         st{};
        catenae::no_workspace ws{};
        ASSERT_EQ(bank->run(st, ws, halved, alone), 256u);
        EXPECT_TRUE(catenae_test::bit_equal(out, alone));
    }

    // --- The response -------------------------------------------------------------------------------

    /// What a case's bands measure against the closed form.
    struct deviations {
        long double closed  = 0; ///< the worst distance from the closed form, dB, at any point asked
        long double centre  = 0; ///< the worst distance of a centre from 0 dB
        long double edge    = 0; ///< the worst distance of an edge from one half in power
        std::size_t at_band = 0; ///< the band of the worst distance from the closed form
    };

    /// Every band of `spec` at its centre, its two edges and its neighbours' centres: the stage's
    /// output transformed, against the Butterworth band-pass of the spec's own numbers.
    template <typename S, std::size_t Bands, std::size_t Sections>
    deviations measured(const sketch::filter_bank_spec<S, Bands>& spec, bool print_low) {
        using bank_t = sketch::filter_bank<S, 1, Bands, Sections>;
        bank_test::rows_of<S, Bands, Sections> rows{};
        const auto                             bank = bank_test::made_of<bank_t>(spec, rows);
        deviations                             worst{};
        EXPECT_TRUE(bank.has_value());
        if (!bank.has_value()) {
            return worst;
        }
        const std::size_t    frames = bank->practical_tail_frames() * (sizeof(S) == 8 ? 2 : 1) + 64;
        const std::vector<S> out    = bank_test::impulse_response(*bank, frames);
        const long double    half   = bank_test::power_db(0.5L);
        for (std::size_t b = 0; b < Bands; ++b) {
            const bank_test::band_form form = bank_test::form_of(spec.bands.centre[b], spec.bands.q[b], spec.fit);
            const long double          c    = bank_test::wide(spec.bands.centre[b]);
            const auto                 see  = [&](long double f) {
                const long double got = bank_test::db(bank_test::transform_at(out, Bands, b, f).gain());
                const long double want = bank_test::db(bank_test::butterworth_gain(form, Sections, f));
                if (std::fabs(got - want) > worst.closed) {
                    worst.closed  = std::fabs(got - want);
                    worst.at_band = b;
                }
                return got;
            };
            const long double at_centre = see(c);
            worst.centre                = std::fabs(at_centre) > worst.centre ? std::fabs(at_centre) : worst.centre;
            std::array<long double, 2> at_edge{};
            if (spec.fit == band_fit::edges) {
                const std::array<long double, 2> edge = bank_test::edges_of(spec.bands.centre[b], spec.bands.q[b]);
                for (std::size_t e = 0; e < 2; ++e) {
                    at_edge[e] = see(edge[e]);
                    worst.edge = std::fabs(at_edge[e] - half) > worst.edge ? std::fabs(at_edge[e] - half) : worst.edge;
                }
            }
            long double below = 0;
            long double above = 0;
            if (b > 0) {
                below = see(bank_test::wide(spec.bands.centre[b - 1]));
            }
            if (b + 1 < Bands) {
                above = see(bank_test::wide(spec.bands.centre[b + 1]));
            }
            if (print_low && b < 2) {
                std::printf("[ bank ] response:   band %lu (%.6f of the rate): centre %+.5f dB, edges %+.5f and "
                            "%+.5f dB, the next centre above %+.4f dB\n",
                            count(b), plain(c), plain(at_centre), plain(at_edge[0]), plain(at_edge[1]), plain(above));
            }
            static_cast<void>(below);
        }
        return worst;
    }

    template <typename S>
    void third_octaves_at(double rate, long double bound) {
        const sketch::filter_bank_spec<S, 31> spec{bank_test::third_octaves<S>(S(rate)), band_fit::edges};
        const auto                            line = [&](std::size_t sections, const deviations& d) {
            std::printf("[ bank ] response: 31 third-octave bands at %.0f Hz, %s, %lu section(s): within %.2e dB of "
                                                                              "the closed form (band %lu), centres within %.2e dB of 0, edges within %.2e dB of "
                                                                              "-3.0103\n",
                                                   rate, name_of<S>(), count(sections), plain(d.closed), count(d.at_band), plain(d.centre),
                                                   plain(d.edge));
            EXPECT_LT(d.closed, bound) << sections << " section(s) at " << rate;
            EXPECT_LT(d.edge, bound) << sections << " section(s) at " << rate;
        };
        line(1, measured<S, 31, 1>(spec, sizeof(S) == 4));
        line(2, measured<S, 31, 2>(spec, false));
        line(3, measured<S, 31, 3>(spec, sizeof(S) == 4));
    }

    BANK_HOSTED_TEST(bank, a_third_octave_band_is_the_butterworth_band_pass_in_float) {
        // The 20 Hz and 25 Hz bands are bands 0 and 1: at 48 kHz 4.2e-4 and 5.2e-4 of the rate, at
        // 96 kHz half that.
        third_octaves_at<float>(48000.0, 0.05L);
        third_octaves_at<float>(96000.0, 0.05L);
    }

    BANK_HOSTED_TEST(bank, a_third_octave_band_is_the_butterworth_band_pass_in_double) {
        third_octaves_at<double>(48000.0, 1e-7L);
        third_octaves_at<double>(96000.0, 1e-7L);
    }

    template <typename S>
    void other_lists(long double bound) {
        const auto line = [&](const char* what, std::size_t sections, const deviations& d) {
            std::printf("[ bank ] response: %s at 48000 Hz, %s, %lu section(s): within %.2e dB of the closed form, "
                        "centres within %.2e dB of 0, edges within %.2e dB of -3.0103\n",
                        what, name_of<S>(), count(sections), plain(d.closed), plain(d.centre), plain(d.edge));
            EXPECT_LT(d.closed, bound) << what << ", " << sections;
        };
        const sketch::filter_bank_spec<S, 10> octave{bank_test::octaves<S>(S(48000)), band_fit::edges};
        const sketch::filter_bank_spec<S, 24> vocoder{bank_test::vocoder_bands<S>(S(48000)), band_fit::centre};
        line("10 octave bands", 1, measured<S, 10, 1>(octave, false));
        line("10 octave bands", 2, measured<S, 10, 2>(octave, false));
        if (k_board) {
            return;
        }
        line("10 octave bands", 3, measured<S, 10, 3>(octave, false));
        line("10 octave bands", 4, measured<S, 10, 4>(octave, false));
        line("24 bands of Q 20, peak on the centre", 1, measured<S, 24, 1>(vocoder, false));
        line("24 bands of Q 20, peak on the centre", 2, measured<S, 24, 2>(vocoder, false));
    }

    TEST(bank, an_octave_band_and_a_band_of_q_20_are_the_closed_form) {
        // On a board under an emulator: the octave bands in float alone, at one and two sections.
        other_lists<float>(0.05L);
        if (!k_board) {
            other_lists<double>(1e-7L);
        }
    }

    TEST(bank, the_words_are_the_closed_form_in_long_double) {
        // The designer's words alone, with no stage: each band's response from its five words a
        // section, against the Butterworth band-pass of the spec's numbers, at 400 frequencies.
        const auto over = [](auto sections_tag, band_fit fit, long double bound) {
            constexpr std::size_t                sections = decltype(sections_tag)::value;
            sketch::filter_bank_spec<double, 31> spec{bank_test::third_octaves<double>(48000.0), fit};
            const auto table = sketch::filter_bank_table<double, 31, sections>::from_spec(spec);
            ASSERT_TRUE(table.has_value());
            long double worst = 0;
            for (std::size_t b = 0; b < 31; ++b) {
                const bank_test::band_form form = bank_test::form_of(spec.bands.centre[b], spec.bands.q[b], fit);
                for (int i = 0; i < 400; ++i) {
                    // From two octaves below the centre to two above, held under Nyquist.
                    long double f = static_cast<long double>(spec.bands.centre[b])
                                    * std::pow(2.0L, (static_cast<long double>(i) - 200.0L) / 100.0L);
                    f = f > 0.499L ? 0.499L : f;
                    const long double got =
                        std::abs(bank_test::words_response(&table->sections[b * sections], sections, f));
                    const long double want = bank_test::butterworth_gain(form, sections, f);
                    worst                  = std::fabs(bank_test::db(got) - bank_test::db(want)) > worst
                                                 ? std::fabs(bank_test::db(got) - bank_test::db(want))
                                                 : worst;
                }
            }
            std::printf("[ bank ] words: 31 third-octave bands in double, %lu section(s), %s fit: within %.2e dB of "
                        "the closed form at 400 frequencies a band\n",
                        count(sections), fit == band_fit::edges ? "edges" : "centre", plain(worst));
            EXPECT_LT(worst, bound);
        };
        for (const band_fit fit : {band_fit::edges, band_fit::centre}) {
            over(std::integral_constant<std::size_t, 1>{}, fit, 1e-9L);
            over(std::integral_constant<std::size_t, 2>{}, fit, 1e-9L);
            over(std::integral_constant<std::size_t, 3>{}, fit, 1e-9L);
            over(std::integral_constant<std::size_t, 4>{}, fit, 1e-9L);
        }
    }

    TEST(bank, a_band_s_sections_stand_in_the_order_the_designer_states) {
        // The real pole's section first where the band has an odd count, then each pair's two, the
        // lower corner before the upper, the pairs from the most damped to the least.
        sketch::filter_bank_spec<double, 31> spec{bank_test::third_octaves<double>(48000.0), band_fit::edges};
        const auto                           one   = sketch::filter_bank_table<double, 31, 1>::from_spec(spec);
        const auto                           two   = sketch::filter_bank_table<double, 31, 2>::from_spec(spec);
        const auto                           three = sketch::filter_bank_table<double, 31, 3>::from_spec(spec);
        const auto                           four  = sketch::filter_bank_table<double, 31, 4>::from_spec(spec);
        ASSERT_TRUE(one.has_value() && two.has_value() && three.has_value() && four.has_value());
        for (std::size_t b = 0; b < 31; ++b) {
            const double g0 = one->sections[b].g;
            const double d  = one->sections[b].k;
            EXPECT_EQ(bank_test::bits_of(one->sections[b].m1), bank_test::bits_of(d))
                << "one section: its mix is its k";
            EXPECT_LT(two->sections[b * 2].g, g0);
            EXPECT_GT(two->sections[b * 2 + 1].g, g0);
            EXPECT_GT(two->sections[b * 2].m1, two->sections[b * 2 + 1].m1);
            EXPECT_EQ(bank_test::bits_of(three->sections[b * 3].g), bank_test::bits_of(g0)) << "the real pole's first";
            EXPECT_EQ(bank_test::bits_of(three->sections[b * 3].k), bank_test::bits_of(d));
            EXPECT_LT(three->sections[b * 3 + 1].g, g0);
            EXPECT_GT(three->sections[b * 3 + 2].g, g0);
            EXPECT_LT(four->sections[b * 4].g, g0);
            EXPECT_GT(four->sections[b * 4 + 1].g, g0);
            EXPECT_LT(four->sections[b * 4 + 2].g, g0);
            EXPECT_GT(four->sections[b * 4 + 3].g, g0);
            EXPECT_GT(four->sections[b * 4].k, four->sections[b * 4 + 2].k) << "the more damped pair first";
        }
    }

    TEST(bank, near_nyquist_the_two_fits_part) {
        // The 20 kHz third-octave band at 48 kHz: by its edges its two edges are -3 dB and its peak
        // is off the centre; by its centre the peak is on it and the edges are not where the list
        // puts them.
        const auto list = bank_test::third_octaves<double>(48000.0);
        for (const band_fit fit : {band_fit::edges, band_fit::centre}) {
            for (const std::size_t sections : {std::size_t{1}, std::size_t{3}}) {
                const bank_test::band_form       form = bank_test::form_of(list.centre[30], list.q[30], fit);
                const std::array<long double, 2> edge = bank_test::edges_of(list.centre[30], list.q[30]);
                const long double                peak = std::atan(form.g0) / bank_test::k_pi * 48000.0L;
                std::printf(
                    "[ bank ] nyquist: the 20 kHz band at 48 kHz by its %s, %lu section(s): %+.4f dB at the "
                    "centre, %+.4f and %+.4f dB at the list's edges, the peak at %.1f Hz\n",
                    fit == band_fit::edges ? "edges" : "centre", count(sections),
                    plain(bank_test::db(bank_test::butterworth_gain(form, sections, bank_test::wide(list.centre[30])))),
                    plain(bank_test::db(bank_test::butterworth_gain(form, sections, edge[0]))),
                    plain(bank_test::db(bank_test::butterworth_gain(form, sections, edge[1]))), plain(peak));
            }
        }
        // And the stage agrees with those numbers: the closed-form tests above measure every band.
        SUCCEED();
    }

    // --- A band is svf of the same words ------------------------------------------------------------

    /// One band's words through `catenae::svf`: a stage of 1, 2 or 4 sections from a table of the
    /// rows `{g, k, 0, m1, 0}`, and three stages of one section where the band has three. The output
    /// and, where one stage holds the band, its states.
    template <typename S, std::size_t Sections>
    std::vector<S> through_svf(const sketch::band_section<S>* words, const std::vector<S>& x,
                               std::array<sketch::pair<S>, Sections>& ic) {
        const catenae::svf_numbers none{0.0f, 0.0f, 0, 0, 0.0f};
        std::vector<S>             y(x.size(), S{0});
        catenae::no_workspace      ws{};
        if constexpr (Sections == 3) {
            using stage_t    = catenae::svf<S, 1, 1>;
            std::vector<S> a = x;
            for (std::size_t s = 0; s < 3; ++s) {
                typename catenae::svf_design<S, 1>::table_type rows{};
                rows[0] = {words[s].g, words[s].k, S{0}, words[s].m1, S{0}};
                const stage_t           stage(catenae::svf_design<S, 1>::from_table(rows, none, 0));
                typename stage_t::state st{};
                stage.reset(st);
                EXPECT_EQ(stage.run(st, ws, a, y), x.size());
                ic[s] = st.ic[0][0];
                a     = y;
            }
        }
        else {
            using stage_t = catenae::svf<S, 1, Sections>;
            typename catenae::svf_design<S, Sections>::table_type rows{};
            for (std::size_t s = 0; s < Sections; ++s) {
                rows[s] = {words[s].g, words[s].k, S{0}, words[s].m1, S{0}};
            }
            const stage_t           stage(catenae::svf_design<S, Sections>::from_table(rows, none, 0));
            typename stage_t::state st{};
            stage.reset(st);
            EXPECT_EQ(stage.run(st, ws, x, y), x.size());
            ic = st.ic[0];
        }
        return y;
    }

    /// What a bank's output and memory are against `svf`'s over one input.
    struct svf_match {
        bank_test::tally outputs;       ///< each value against svf's
        bank_test::tally states;        ///< each word of memory against svf's
        std::size_t      bank_negative; ///< of the zeros of two signs, those where the bank's is the negative one
    };

    template <typename S, std::size_t Bands, std::size_t Sections>
    svf_match matched(const sketch::filter_bank<S, 1, Bands, Sections>& bank, const std::vector<S>& x) {
        using bank_t                  = sketch::filter_bank<S, 1, Bands, Sections>;
        const std::size_t      frames = x.size();
        std::vector<S>         out(frames * Bands, S{0});
        typename bank_t::state st{};
        catenae::no_workspace  ws{};
        EXPECT_EQ(bank.run(st, ws, x, out), frames);
        svf_match m{};
        for (std::size_t b = 0; b < Bands; ++b) {
            std::array<sketch::pair<S>, Sections> ic{};
            const std::vector<S>                  y = through_svf<S, Sections>(&bank.design().section(b, 0), x, ic);
            for (std::size_t f = 0; f < frames; ++f) {
                const std::size_t zeros = m.outputs.zero_sign;
                m.outputs.add(out[f * Bands + b], y[f]);
                if (m.outputs.zero_sign != zeros && std::signbit(out[f * Bands + b])) {
                    ++m.bank_negative;
                }
            }
            for (std::size_t s = 0; s < Sections; ++s) {
                m.states.add(st.ic[b][0][s][0], ic[s][0]);
                m.states.add(st.ic[b][0][s][1], ic[s][1]);
            }
        }
        return m;
    }

    template <typename S, std::size_t Bands, std::size_t Sections>
    void against_svf(const char* what, const sketch::filter_bank_spec<S, Bands>& spec) {
        using bank_t = sketch::filter_bank<S, 1, Bands, Sections>;
        bank_test::rows_of<S, Bands, Sections> rows{};
        const auto                             bank = bank_test::made_of<bank_t>(spec, rows);
        ASSERT_TRUE(bank.has_value());
        // Noise, whose output is never a zero; and one frame of 1 and then silence, under which the
        // faster bands ring down until the thread flushes them to zero: there the bank writes the
        // zero its last product had the sign of, and svf, which adds the products of its two zero
        // mixes, a positive one.
        const std::size_t noisy  = k_board ? 512 : 4096;
        const std::size_t silent = k_board ? 1024 : 65536;
        std::vector<S>    ring(silent, S{0});
        ring.front()          = S{1};
        const svf_match noise = matched<S, Bands, Sections>(*bank, bank_test::noise<S>(noisy, 5));
        const svf_match rung  = matched<S, Bands, Sections>(*bank, ring);
        std::printf("[ bank ] svf: %s, %s, %lu section(s): under noise, of %lu values %lu are svf's bits, %lu zeros "
                    "of the other sign, %lu differ; under one frame of 1 and silence, of %lu values %lu are svf's "
                    "bits, %lu zeros of the other sign (the bank's the negative one in %lu), %lu differ; of %lu "
                    "states %lu the same bits, %lu differ\n",
                    what, name_of<S>(), count(Sections), count(noisy * Bands), count(noise.outputs.same),
                    count(noise.outputs.zero_sign), count(noise.outputs.differs), count(silent * Bands),
                    count(rung.outputs.same), count(rung.outputs.zero_sign), count(rung.bank_negative),
                    count(rung.outputs.differs), count(4 * Sections * Bands),
                    count(noise.states.same + rung.states.same),
                    count(noise.states.differs + noise.states.zero_sign + rung.states.differs + rung.states.zero_sign));
        EXPECT_EQ(noise.outputs.differs, 0u);
        EXPECT_EQ(noise.outputs.zero_sign, 0u) << "noise through a band is never a zero";
        EXPECT_EQ(rung.outputs.differs, 0u) << "the same value at every frame";
        EXPECT_EQ(rung.bank_negative, rung.outputs.zero_sign) << "where the zeros' signs differ the bank's is negative";
        EXPECT_EQ(noise.states.differs + noise.states.zero_sign, 0u);
        EXPECT_EQ(rung.states.differs, 0u);
        if (!k_board) {
            // On the host the silence is long enough for a band to be flushed to zero, so the line
            // above counts zeros and is not 0 for want of one.
            EXPECT_GT(rung.outputs.zero_sign, 0u) << "the ring-down reaches a zero";
        }
    }

    template <typename S>
    class banks_in : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(banks_in, formats, );

    TYPED_TEST(banks_in, a_band_is_svf_of_the_same_words) {
        using S = TypeParam;
        const sketch::filter_bank_spec<S, 31> third{bank_test::third_octaves<S>(S(48000)), band_fit::edges};
        const sketch::filter_bank_spec<S, 24> vocoder{bank_test::vocoder_bands<S>(S(48000)), band_fit::centre};
        against_svf<S, 31, 1>("31 third-octave bands", third);
        against_svf<S, 31, 2>("31 third-octave bands", third);
        against_svf<S, 31, 3>("31 third-octave bands", third);
        against_svf<S, 31, 4>("31 third-octave bands", third);
        against_svf<S, 24, 1>("24 bands of Q 20", vocoder);
        against_svf<S, 24, 2>("24 bands of Q 20", vocoder);
    }

    // --- A design that steps ------------------------------------------------------------------------

    /// One frame of one section, written again here from Simper's equations.
    template <typename S>
    S reference_section(const sketch::band_section<S>& w, std::array<S, 2>& ic, S x) {
        const S v3 = x - ic[1];
        const S v1 = w.a1 * ic[0] + w.a2 * v3;
        const S v2 = ic[1] + w.g * v1;
        ic[0]      = S{2} * v1 - ic[0];
        ic[1]      = S{2} * v2 - ic[1];
        return w.m1 * v1;
    }

    TYPED_TEST(banks_in, a_design_set_is_run_from_the_next_frame_over_the_memory_left) {
        using S                                     = TypeParam;
        constexpr std::size_t bands                 = 24;
        constexpr std::size_t sections              = 2;
        constexpr std::size_t ch                    = 2;
        using bank_t                                = sketch::filter_bank<S, ch, bands, sections>;
        const auto                             list = bank_test::vocoder_bands<S>(S(48000));
        bank_test::rows_of<S, bands, sections> rows_a{};
        bank_test::rows_of<S, bands, sections> rows_b{};
        const auto a = bank_test::made_of<bank_t>(sketch::filter_bank_spec<S, bands>{list, band_fit::centre}, rows_a);
        const auto b =
            bank_test::made_of<bank_t>(sketch::filter_bank_spec<S, bands>{list.with_q(S(5)), band_fit::centre}, rows_b);
        ASSERT_TRUE(a.has_value() && b.has_value());
        const std::size_t    first  = 301;
        const std::size_t    second = 211;
        const std::vector<S> x      = bank_test::noise<S>((first + second) * ch, 11);
        std::vector<S>       out((first + second) * bands * ch, S{0});

        bank_t                 bank = *a;
        typename bank_t::state st{};
        catenae::no_workspace  ws{};
        ASSERT_EQ(bank.run(st, ws, catenae::span<const S>(x.data(), first * ch),
                           catenae::span<S>(out.data(), first * bands * ch)),
                  first);
        const typename bank_t::state before = st;
        bank.set_design(b->design());
        EXPECT_EQ(std::memcmp(&before, &st, sizeof(st)), 0) << "set_design() is the configuration's: the state is kept";
        ASSERT_EQ(bank.run(st, ws, catenae::span<const S>(x.data() + first * ch, second * ch),
                           catenae::span<S>(out.data() + first * bands * ch, second * bands * ch)),
                  second);

        // The same frames by the equations, the words changing between frame `first - 1` and `first`.
        std::vector<S> want(out.size(), S{0});
        for (std::size_t band = 0; band < bands; ++band) {
            for (std::size_t c = 0; c < ch; ++c) {
                std::array<std::array<S, 2>, sections> ic{};
                for (std::size_t f = 0; f < first + second; ++f) {
                    const bank_t& now = f < first ? *a : *b;
                    S             v   = x[f * ch + c];
                    for (std::size_t s = 0; s < sections; ++s) {
                        v = reference_section(now.design().section(band, s), ic[s], v);
                    }
                    want[f * bands * ch + band * ch + c] = v;
                }
            }
        }
        EXPECT_TRUE(catenae_test::bit_equal(out, want));
    }

    TYPED_TEST(banks_in, a_design_of_the_same_words_changes_nothing) {
        using S      = TypeParam;
        using bank_t = sketch::filter_bank<S, 2, 10, 2>;
        const sketch::filter_bank_spec<S, 10> spec{bank_test::octaves<S>(S(48000)), band_fit::edges};
        bank_test::rows_of<S, 10, 2>          rows_a{};
        bank_test::rows_of<S, 10, 2>          rows_b{};
        const auto                            a = bank_test::made_of<bank_t>(spec, rows_a);
        const auto                            b = bank_test::made_of<bank_t>(spec, rows_b);
        ASSERT_TRUE(a.has_value() && b.has_value());
        if (bank_t::design_type::holds_by_value) {
            EXPECT_EQ(std::memcmp(&*a, &*b, sizeof(bank_t)), 0) << "the same spec is the same words";
        }
        EXPECT_EQ(std::memcmp(a->design().data(), b->design().data(), sizeof(rows_a)), 0);
        const std::vector<S>   x = bank_test::noise<S>(600 * 2, 17);
        std::vector<S>         whole(600 * 20, S{0});
        std::vector<S>         parts(600 * 20, S{0});
        catenae::no_workspace  ws{};
        typename bank_t::state st{};
        ASSERT_EQ(a->run(st, ws, x, whole), 600u);
        bank_t                 bank = *a;
        typename bank_t::state again{};
        ASSERT_EQ(
            bank.run(again, ws, catenae::span<const S>(x.data(), 250 * 2), catenae::span<S>(parts.data(), 250 * 20)),
            250u);
        bank.set_design(b->design());
        ASSERT_EQ(bank.run(again, ws, catenae::span<const S>(x.data() + 250 * 2, 350 * 2),
                           catenae::span<S>(parts.data() + 250 * 20, 350 * 20)),
                  350u);
        EXPECT_TRUE(catenae_test::bit_equal(whole, parts));
    }

    TEST(bank, a_step_under_a_tone_clicks) {
        // A band of Q 20 at 1 kHz carrying a tone at its centre, stepped to Q 5: both designs pass
        // the tone at 0 dB, and the memory the sharper one left is four times what the wider one
        // holds, so the output leaps and decays.
        using bank_t      = sketch::filter_bank<double, 1, 1>;
        const double f    = 1000.0 / 48000.0;
        const auto   make = [&](double q) {
            return bank_t::from_spec({sketch::normalized_bands<double, 1>{{f}, {q}}, band_fit::centre});
        };
        const auto sharp = make(20.0);
        const auto wide  = make(5.0);
        ASSERT_TRUE(sharp.has_value() && wide.has_value());
        // The step falls on a peak of the tone, the worst frame for it: 12 frames into a period.
        const std::size_t   before = 48012;
        const std::size_t   after  = 4800;
        std::vector<double> x(before + after);
        for (std::size_t n = 0; n < x.size(); ++n) {
            x[n] = static_cast<double>(
                std::sin(2.0L * bank_test::k_pi * 1000.0L * static_cast<long double>(n) / 48000.0L));
        }
        std::vector<double>   y(x.size(), 0.0);
        bank_t                bank = *sharp;
        bank_t::state         st{};
        catenae::no_workspace ws{};
        ASSERT_EQ(
            bank.run(st, ws, catenae::span<const double>(x.data(), before), catenae::span<double>(y.data(), before)),
            before);
        bank.set_design(wide->design());
        ASSERT_EQ(bank.run(st, ws, catenae::span<const double>(x.data() + before, after),
                           catenae::span<double>(y.data() + before, after)),
                  after);
        // The peak of each period of 48 frames after the step.
        long double leap    = 0;
        std::size_t settled = 0;
        for (std::size_t p = 0; p < after / 48; ++p) {
            long double peak = 0;
            for (std::size_t n = 0; n < 48; ++n) {
                const long double v = std::fabs(static_cast<long double>(y[before + p * 48 + n]));
                peak                = v > peak ? v : peak;
            }
            leap = peak > leap ? peak : leap;
            if (std::fabs(bank_test::db(peak)) > 0.1L) {
                settled = (p + 1) * 48;
            }
        }
        std::printf("[ bank ] step: a band at 1 kHz under a tone at its centre, Q 20 stepped to Q 5: the output "
                    "leaps to %+.2f dB of the tone and is within 0.1 dB of it %lu frames on\n",
                    plain(bank_test::db(leap)), count(settled));
        EXPECT_GT(bank_test::db(leap), 11.8L);
        EXPECT_LT(bank_test::db(leap), 12.1L);
        EXPECT_LT(settled, 1000u);
    }

    // --- What the designer refuses ------------------------------------------------------------------

    TYPED_TEST(banks_in, a_refusal_says_which_band) {
        using S              = TypeParam;
        using table_t        = sketch::filter_bank_table<S, 31, 1>;
        using spec_t         = sketch::filter_bank_spec<S, 31>;
        const auto status_of = [](const spec_t& spec) {
            const auto made = table_t::from_spec(spec);
            return made.has_value() ? 0 : static_cast<int>(made.error());
        };
        const int out_of_range = static_cast<int>(catenae::status::out_of_range);
        const int invalid      = static_cast<int>(catenae::status::invalid_argument);

        // At 44.1 kHz the top third-octave band's upper edge, 22.39 kHz, is past Nyquist: by its edges
        // it is held (test_held_edge.cpp), by its centre its peak is on 19.95 kHz, and neither is
        // refused.
        const spec_t cd{bank_test::third_octaves<S>(S(44100)), band_fit::edges};
        EXPECT_EQ(status_of(cd), 0);
        EXPECT_EQ(table_t::refused_band(cd), 31u);
        const spec_t cd_centre{bank_test::third_octaves<S>(S(44100)), band_fit::centre};
        EXPECT_EQ(status_of(cd_centre), 0);
        EXPECT_EQ(table_t::refused_band(cd_centre), 31u);
        // A rate a little lower takes the same centre past 0.49 of it, which the seam still accepts:
        // by its edges the band is refused, and by its centre it stands.
        const spec_t past = bank_test::refused_at_the_top<S>();
        EXPECT_EQ(status_of(past), out_of_range);
        EXPECT_EQ(table_t::refused_band(past), 30u);
        EXPECT_EQ(status_of(past.with_fit(band_fit::centre)), 0);
        // At 48 kHz every band is designed either way.
        const spec_t good{bank_test::third_octaves<S>(S(48000)), band_fit::edges};
        EXPECT_EQ(status_of(good), 0);
        EXPECT_EQ(table_t::refused_band(good), 31u);

        // A band whose lower edge is below the format's lowest corner.
        spec_t low          = good;
        low.bands.centre[0] = catenae::svf_min_frequency<S> * S(1.05);
        EXPECT_EQ(status_of(low), out_of_range);
        EXPECT_EQ(table_t::refused_band(low), 0u);
        // By its centre that band stands, and one below the lowest corner does not.
        low.fit = band_fit::centre;
        EXPECT_EQ(status_of(low), 0);
        low.bands.centre[0] = catenae::svf_min_frequency<S> * S(0.9);
        EXPECT_EQ(status_of(low), out_of_range);
        EXPECT_EQ(table_t::refused_band(low), 0u);

        // A Q no section holds: at one section the kernel's least k, 1/100, is a Q of 100.
        spec_t sharp{good.bands, band_fit::centre};
        sharp.bands.q[7] = S(150);
        EXPECT_EQ(status_of(sharp), out_of_range);
        EXPECT_EQ(table_t::refused_band(sharp), 7u);
        // And one too wide: k above 16.
        spec_t wide{good.bands, band_fit::centre};
        wide.bands.q[12] = S(0.05);
        EXPECT_EQ(status_of(wide), out_of_range);
        EXPECT_EQ(table_t::refused_band(wide), 12u);

        // A number that is none: not finite, zero or below it.
        for (const S bad : {S(0), S(-1), std::numeric_limits<S>::infinity(), std::numeric_limits<S>::quiet_NaN()}) {
            spec_t q     = good;
            q.bands.q[3] = bad;
            EXPECT_EQ(status_of(q), invalid);
            EXPECT_EQ(table_t::refused_band(q), 3u);
            spec_t c           = good;
            c.bands.centre[29] = bad;
            EXPECT_EQ(status_of(c), invalid);
            EXPECT_EQ(table_t::refused_band(c), 29u);
        }
        // The first band refused is the one named.
        spec_t two      = good;
        two.bands.q[20] = S(0);
        two.bands.q[9]  = S(-3);
        EXPECT_EQ(table_t::refused_band(two), 9u);
        std::printf("[ bank ] refusals: %s: the 31 third-octave bands at 40500 Hz, whose top centre is at %.4f of the "
                    "rate, are refused by their edges, out_of_range at band %lu, and designed by their centres; each "
                    "refusal names its band\n",
                    name_of<S>(), static_cast<double>(past.bands.centre[30]), count(table_t::refused_band(past)));
    }

    /// What the 31 third-octave bands, 20 Hz to 20 kHz, come to at `rate` in `S`: -2 where the seam's
    /// `at_rate()` refuses the list, and else the first band the bank's designer refuses at that
    /// fit and order, 31 where it refuses none.
    template <typename S, std::size_t Sections>
    int list_at(double rate, band_fit fit) {
        const auto list = sketch::standard_bands<31>(S(20), S(20000));
        const auto at   = sketch::at_rate<S>(*list, S(rate));
        if (!at.has_value()) {
            return -2;
        }
        return static_cast<int>(
            sketch::filter_bank_table<S, 31, Sections>::refused_band(sketch::filter_bank_spec<S, 31>{*at, fit}));
    }

    TYPED_TEST(banks_in, the_rates_that_hold_the_third_octave_list) {
        // The RTA's list has a lowest rate and, in float, a highest: its top band's centre, 19.95 kHz,
        // is past 0.49 of any rate under 40.7 kHz, and its bottom band's lower edge, 17.8 Hz, is under
        // float's lowest corner at 192 kHz. At 44.1 kHz the top band's upper edge is held. Each rate a
        // converter names, each fit, one section and three.
        using S                              = TypeParam;
        const bool                  in_float = sizeof(S) == 4;
        const std::array<double, 9> rates    = {22050.0, 32000.0,  44100.0,  48000.0, 88200.0,
                                                96000.0, 176400.0, 192000.0, 384000.0};
        const auto                  say      = [](int band, char* words, std::size_t size) {
            if (band == -2) {
                std::snprintf(words, size, "no list");
            }
            else if (band == 31) {
                std::snprintf(words, size, "designed");
            }
            else {
                std::snprintf(words, size, "refused at band %d", band);
            }
        };
        std::array<std::array<int, 4>, 9> got{};
        for (std::size_t r = 0; r < rates.size(); ++r) {
            got[r] = {list_at<S, 1>(rates[r], band_fit::edges), list_at<S, 3>(rates[r], band_fit::edges),
                      list_at<S, 1>(rates[r], band_fit::centre), list_at<S, 3>(rates[r], band_fit::centre)};
            std::array<std::array<char, 24>, 4> words{};
            for (std::size_t i = 0; i < 4; ++i) {
                say(got[r][i], words[i].data(), words[i].size());
            }
            std::printf("[ bank ] rates: %s, the 31 third-octave bands at %.0f Hz: by edges %s at 1 section and %s at "
                        "3; by centre %s at 1 section and %s at 3\n",
                        name_of<S>(), rates[r], words[0].data(), words[1].data(), words[2].data(), words[3].data());
        }
        const std::array<int, 4> none  = {-2, -2, -2, -2};
        const std::array<int, 4> every = {31, 31, 31, 31};
        // At 32 kHz and below the list's top centre is past Nyquist and the seam gives no list.
        EXPECT_EQ(got[0], none);
        EXPECT_EQ(got[1], none);
        // From 44.1 kHz to 176.4 kHz every band is designed, either fit, either order, either format.
        for (std::size_t r = 2; r <= 6; ++r) {
            EXPECT_EQ(got[r], every) << rates[r];
        }
        if (in_float) {
            // At 192 kHz float's lowest corner, 1e-4 of the rate, is 19.2 Hz: the 20 Hz band's lower
            // edge is under it, and at three sections so is a section's corner by its centre.
            const std::array<int, 4> bottom = {0, 0, 31, 0};
            EXPECT_EQ(got[7], bottom);
            // At 384 kHz the 20 Hz centre itself is under it and the seam gives no list.
            EXPECT_EQ(got[8], none);
        }
        else {
            EXPECT_EQ(got[7], every);
            EXPECT_EQ(got[8], every);
        }
    }

    TYPED_TEST(banks_in, a_refused_spec_leaves_the_caller_s_table_as_it_was) {
        // A bank views the table its caller keeps. A spec the designer refuses at its last band,
        // after it has designed the thirty before, must leave that table, and so the bank that
        // still views it, as they were; and so must a meter's spec, which goes through the same
        // call, refused for its bank or for its time constant.
        using S       = TypeParam;
        using bank_t  = sketch::filter_bank<S, 1, 31, 1>;
        using meter_t = sketch::band_meter<S, 1, 31, 1>;
        using spec_t  = sketch::filter_bank_spec<S, 31>;
        static bank_test::rows_of<S, 31, 1> table{};
        const spec_t                        good{bank_test::third_octaves<S>(S(48000)), band_fit::edges};
        const spec_t                        past = bank_test::refused_at_the_top<S>();
        const spec_t                        other{good.bands.with_q(S(8)), band_fit::centre};
        const auto                          bank = bank_t::from_spec(good, table);
        ASSERT_TRUE(bank.has_value());
        const bank_test::rows_of<S, 31, 1> before = table;
        const std::vector<S>               x      = bank_test::noise<S>(64, 37);
        const auto                         ran    = [&] {
            std::vector<S>         out(64 * 31, S{0});
            typename bank_t::state st{};
            catenae::no_workspace  ws{};
            EXPECT_EQ(bank->run(st, ws, x, out), 64u);
            return out;
        };
        const auto changed = [&] {
            std::size_t n = 0;
            for (std::size_t i = 0; i < 31; ++i) {
                n += std::memcmp(&before[i], &table[i], sizeof(table[i])) != 0 ? 1u : 0u;
            }
            return n;
        };
        const std::vector<S> first = ran();

        const auto refused = bank_t::from_spec(past, table);
        ASSERT_FALSE(refused.has_value());
        EXPECT_EQ(static_cast<int>(refused.error()), static_cast<int>(catenae::status::out_of_range));
        EXPECT_EQ((sketch::filter_bank_table<S, 31, 1>::refused_band(past)), 30u) << "refused at its last band";
        const std::size_t after_bank = changed();
        EXPECT_EQ(after_bank, 0u) << "a refused spec writes no row";

        const auto no_bank = meter_t::from_spec({past, S(6000)}, table);
        ASSERT_FALSE(no_bank.has_value());
        EXPECT_EQ(static_cast<int>(no_bank.error()), static_cast<int>(catenae::status::out_of_range));
        const auto no_time = meter_t::from_spec({other, S(0)}, table);
        ASSERT_FALSE(no_time.has_value());
        EXPECT_EQ(static_cast<int>(no_time.error()), static_cast<int>(catenae::status::invalid_argument));
        const std::size_t after_meter = changed();
        EXPECT_EQ(after_meter, 0u) << "nor does a meter's refused spec";

        const std::vector<S> second = ran();
        EXPECT_TRUE(catenae_test::bit_equal(first, second)) << "the bank that views the table is the bank it was";

        // A spec that is made writes the table, every row of it.
        const auto made = bank_t::from_spec(other, table);
        ASSERT_TRUE(made.has_value());
        const std::size_t after_made = changed();
        EXPECT_EQ(after_made, 31u);
        std::printf("[ bank ] refused: %s: a bank views a table of 31 sections; from_spec(spec, table) of a spec "
                    "refused at band 30 leaves %lu of them changed, a meter's refused specs %lu, and the bank "
                    "writes the bits it wrote; a spec that is made changes %lu\n",
                    name_of<S>(), count(after_bank), count(after_meter), count(after_made));
    }

    /// The sharpest band designed at `hertz` at 48 kHz at an order and a fit, to a hundredth of Q on
    /// a host and to a whole Q on a board, and the widest.
    template <std::size_t Sections>
    std::array<double, 2> q_range(double hertz, band_fit fit) {
        const auto accepted = [&](double q) {
            return sketch::filter_bank_table<double, 1, Sections>::from_spec(
                       {sketch::normalized_bands<double, 1>{{hertz / 48000.0}, {q}}, fit})
                .has_value();
        };
        double sharpest = 0.0;
        for (int i = 100; i <= 40000; i += k_board ? 100 : 1) {
            if (accepted(static_cast<double>(i) / 100.0)) {
                sharpest = static_cast<double>(i) / 100.0;
            }
        }
        double widest = 0.0;
        for (int n = 1; n <= 400; ++n) {
            // Q of 4/n: 4, 2, 4/3, 1 ... down to 0.01.
            if (accepted(4.0 / static_cast<double>(n))) {
                widest = 4.0 / static_cast<double>(n);
            }
        }
        std::printf("[ bank ] range: a band at %.0f Hz at 48 kHz by its %s, %lu section(s): the sharpest Q designed "
                    "is %.2f and the widest %.4f\n",
                    hertz, fit == band_fit::edges ? "edges" : "centre", count(Sections), sharpest, widest);
        return {sharpest, widest};
    }

    /// How many of the counts I + 1 a default spec is made at, `Sections` sections a band.
    template <typename S, std::size_t Sections, std::size_t... I>
    std::size_t defaults_made(std::index_sequence<I...>) {
        return (
            (sketch::filter_bank_table<S, I + 1, Sections>::refused_band(sketch::filter_bank_spec<S, I + 1>{}) == I + 1
                 ? std::size_t{1}
                 : std::size_t{0})
            + ...);
    }

    template <typename S>
    void default_specs_are_made() {
        constexpr std::make_index_sequence<64> all{};
        const std::array<std::size_t, 4>       made = {defaults_made<S, 1>(all), defaults_made<S, 2>(all),
                                                       defaults_made<S, 3>(all), defaults_made<S, 4>(all)};
        for (const std::size_t n : made) {
            EXPECT_EQ(n, 64U);
        }
        std::printf("[ bank ] default: %s, a default spec of 1 to 64 bands is made at %lu, %lu, %lu and %lu of the 64 "
                    "counts with 1 to 4 sections\n",
                    name_of<S>(), count(made[0]), count(made[1]), count(made[2]), count(made[3]));
    }

    BANK_HOSTED_TEST(bank, a_default_spec_is_made_at_every_count_of_bands) {
        default_specs_are_made<float>();
        default_specs_are_made<double>();
    }

    /// Whether every band of the default list of `bands` bands is designed, each by itself: the list's own
    /// two rules, 50 Hz to 20 kHz at 48 kHz side by side, at a count that is a number here and not a type.
    template <typename S, std::size_t Sections>
    bool default_list_made(std::size_t bands) {
        const double ratio = std::pow(400.0, 1.0 / static_cast<double>(bands));
        const S      q     = static_cast<S>(std::sqrt(ratio) / (ratio - 1.0));
        for (std::size_t b = 0; b < bands; ++b) {
            const double at     = (static_cast<double>(b) + 0.5) / static_cast<double>(bands);
            const S      centre = static_cast<S>(50.0 / 48000.0 * std::pow(400.0, at));
            if (!sketch::filter_bank_table<S, 1, Sections>::from_spec({{{centre}, {q}}, band_fit::edges})) {
                return false;
            }
        }
        return true;
    }

    template <typename S, std::size_t Sections, std::size_t Last>
    void default_made_to() {
        std::size_t bands = 2;
        while (bands < 1000 && default_list_made<S, Sections>(bands)) {
            ++bands;
        }
        EXPECT_EQ(bands - 1, Last);
        // The type's own default list on either side of it.
        static const sketch::filter_bank_spec<S, Last>     made{};
        static const sketch::filter_bank_spec<S, Last + 1> past{};
        EXPECT_EQ((sketch::filter_bank_table<S, Last, Sections>::refused_band(made)), Last) << "none is refused";
        EXPECT_LT((sketch::filter_bank_table<S, Last + 1, Sections>::refused_band(past)), Last + 1);
        std::printf("[ bank ] default: %s, %lu section(s): a default spec is made at every count to %lu bands and "
                    "refused at %lu, whose bands are of Q %.1f\n",
                    name_of<S>(), count(Sections), count(bands - 1), count(bands),
                    static_cast<double>(past.bands.q[0]));
    }

    BANK_HOSTED_TEST(bank, a_default_spec_is_made_to_the_count_its_sharpest_section_holds) {
        // More bands over the same decades are sharper ones, and a section's damping is 1/100 at least.
        default_made_to<float, 1, 599>();
        default_made_to<float, 2, 423>();
        default_made_to<float, 3, 299>();
        default_made_to<float, 4, 229>();
        default_made_to<double, 1, 599>();
        default_made_to<double, 2, 423>();
        default_made_to<double, 3, 299>();
        default_made_to<double, 4, 229>();
    }

    template <typename S>
    void a_default_spec_is_what_it_says() {
        // Bands of one ratio's width side by side, the first edge at 50 Hz and the last at 20 kHz.
        constexpr sketch::filter_bank_spec<S, 31> spec{};
        const double                              near = sizeof(S) == 4 ? 2e-5 : 1e-12;
        const auto                                edge = sketch::band_edges(spec.bands);
        EXPECT_NEAR(static_cast<double>(edge[0]) * 48000.0, 50.0, 50.0 * near);
        EXPECT_NEAR(static_cast<double>(edge[31]) * 48000.0, 20000.0, 20000.0 * near);
        const double ratio = std::pow(400.0, 1.0 / 31.0);
        for (std::size_t i = 0; i < 31; ++i) {
            EXPECT_NEAR(static_cast<double>(edge[i + 1]) / static_cast<double>(edge[i]), ratio, ratio * near);
            EXPECT_NEAR(static_cast<double>(spec.bands.q[i]), std::sqrt(ratio) / (ratio - 1.0), 200.0 * near);
        }
        EXPECT_EQ(spec.fit, band_fit::edges);
        // One band is the octave about 1 kHz.
        constexpr sketch::filter_bank_spec<S, 1> one{};
        EXPECT_EQ(one.bands.centre[0], S(1000) / S(48000));
        EXPECT_NEAR(static_cast<double>(one.bands.q[0]), std::sqrt(2.0), near);
    }

    TEST(bank, a_default_spec_is_bands_of_one_width_side_by_side) {
        a_default_spec_is_what_it_says<float>();
        a_default_spec_is_what_it_says<double>();
        ASSERT_TRUE((sketch::filter_bank<float, 2, 10>::from_spec({}).has_value()));
    }

    TEST(bank, an_uneven_list_s_bands_do_not_meet_at_its_edges) {
        // A band is a centre and one Q, so its two edges are even about its centre, in ratio, and
        // `band_edges()`, the list's own, are the means of neighbouring centres. The two are one where the
        // centres are evenly spaced; elsewhere a band is as wide as the list has it and stands to one side.
        using bank_t                      = sketch::filter_bank<double, 1, 4>;
        const std::array<double, 4> hertz = {100.0, 200.0, 1000.0, 4000.0};
        const auto                  list  = sketch::at_rate<double>(*sketch::explicit_bands(hertz), 48000.0);
        ASSERT_TRUE(list.has_value());
        const auto bank = bank_t::from_spec({*list, band_fit::edges});
        ASSERT_TRUE(bank.has_value());
        const auto theirs = sketch::band_edges(*list);
        const auto third  = [&](std::size_t b, double f) {
            return plain(bank_test::db(
                std::abs(bank_test::words_response(&bank->design().section(b, 0), 1, static_cast<long double>(f)))));
        };
        const std::array<std::array<double, 4>, 2> want = {
            {{141.4214, 447.2136, 98.8522, 404.6445}, {447.2136, 2000.0, 489.6188, 2042.4052}}};
        for (std::size_t i = 0; i < 2; ++i) {
            const std::size_t b     = i + 1;
            const auto        edges = bank_test::edges_of(list->centre[b], list->q[b]);
            const double      low   = plain(edges[0]);
            const double      high  = plain(edges[1]);
            EXPECT_NEAR(theirs[b] * 48000.0, want[i][0], 0.01);
            EXPECT_NEAR(theirs[b + 1] * 48000.0, want[i][1], 0.01);
            EXPECT_NEAR(low * 48000.0, want[i][2], 0.01);
            EXPECT_NEAR(high * 48000.0, want[i][3], 0.01);
            EXPECT_NEAR(third(b, low), -3.0103, 1e-4) << "the band's own edges are its -3 dB points";
            EXPECT_NEAR(third(b, high), -3.0103, 1e-4);
            EXPECT_NEAR(high - low, theirs[b + 1] - theirs[b], 1e-12) << "as wide as the list has it";
            std::printf("[ bank ] uneven: of centres 100, 200, 1000 and 4000 Hz the band at %.0f Hz is -3 dB at %.1f "
                        "and %.1f Hz; the list's edges are %.1f and %.1f, where it stands at %+.2f and %+.2f dB\n",
                        hertz[b], low * 48000.0, high * 48000.0, theirs[b] * 48000.0, theirs[b + 1] * 48000.0,
                        third(b, theirs[b]), third(b, theirs[b + 1]));
        }
    }

    TEST(bank, two_bands_of_one_centre_are_made) {
        // `explicit_bands()` refuses a list that does not ascend and the bank asks nothing of the order: a
        // list written as an aggregate may hold a centre twice, as a vocoder's does whose upper centres
        // are held under the top of a low rate, and the two bands are the same words and the same output.
        using bank_t = sketch::filter_bank<float, 1, 4, 2>;
        EXPECT_FALSE(sketch::explicit_bands(std::array<float, 4>{0.1f, 0.2f, 0.45f, 0.45f}).has_value());
        sketch::filter_bank_spec<float, 4> spec{};
        spec.bands.centre = {0.1f, 0.2f, 0.45f, 0.45f};
        spec.bands.q      = {20.0f, 20.0f, 20.0f, 20.0f};
        spec.fit          = band_fit::centre;
        const auto bank   = bank_t::from_spec(spec);
        ASSERT_TRUE(bank.has_value());
        const std::vector<float> x = bank_test::noise<float>(256, 5);
        std::vector<float>       y(256 * 4);
        bank_t::state            st{};
        catenae::no_workspace    ws{};
        ASSERT_EQ(bank->run(st, ws, x, y), 256u);
        float loudest = 0.0f;
        for (std::size_t f = 0; f < 256; ++f) {
            ASSERT_EQ(bank_test::bits_of(y[f * 4 + 2]), bank_test::bits_of(y[f * 4 + 3])) << f;
            loudest = std::max(loudest, std::fabs(y[f * 4 + 3]));
        }
        EXPECT_GT(loudest, 0.01f);
    }

    TEST(bank, the_sharpest_band_each_order_holds) {
        // A section's k is held from 1/100 to 16, and the bound is on the band the designer makes:
        // by its centre that band's Q is the spec's, so at one section the sharpest is 100 wherever
        // the centre is; by its edges the band's Q on the tangent's scale is the spec's less what the
        // warp narrows, so high in the band a Q past 100 is designed.
        const std::array<double, 2> one   = q_range<1>(1000.0, band_fit::centre);
        const std::array<double, 2> two   = q_range<2>(1000.0, band_fit::centre);
        const std::array<double, 2> three = q_range<3>(1000.0, band_fit::centre);
        const std::array<double, 2> four  = q_range<4>(1000.0, band_fit::centre);
        EXPECT_NEAR(one[0], 100.0, 1e-9);
        EXPECT_LT(one[1], 0.07) << "and the widest a Q of 1/16, a k of 16";
        EXPECT_LT(two[0], 100.0);
        EXPECT_LT(three[0], two[0]);
        EXPECT_LT(four[0], three[0]);
        EXPECT_GE(four[0], 20.0) << "a vocoder's Q of 20 stands at every order";
        if (!k_board) {
            EXPECT_NEAR(q_range<1>(10000.0, band_fit::centre)[0], 100.0, 1e-9);
            const std::array<double, 2> low_edges = q_range<1>(1000.0, band_fit::edges);
            EXPECT_NEAR(low_edges[0], 100.0, 0.5) << "low in the band the two fits are all but one";
            const std::array<double, 2> high_one = q_range<1>(10000.0, band_fit::edges);
            EXPECT_GT(high_one[0], 105.0) << "by its edges at 10 kHz a Q past 100 is designed";
            const double high_two   = q_range<2>(10000.0, band_fit::edges)[0];
            const double high_three = q_range<3>(10000.0, band_fit::edges)[0];
            const double high_four  = q_range<4>(10000.0, band_fit::edges)[0];
            EXPECT_GT(high_two, two[0]);
            EXPECT_GT(high_three, three[0]);
            EXPECT_GT(high_four, four[0]);
        }
    }

    TEST(bank, a_table_of_words_no_stage_runs_is_rejected) {
        using design_t = sketch::filter_bank_design<float, 10, 1>;
        const auto good =
            sketch::filter_bank_table<float, 10, 1>::from_spec({bank_test::octaves<float>(48000.0f), band_fit::edges});
        ASSERT_TRUE(good.has_value());
        // The table as designed is taken, and is the design from_spec() makes.
        const design_t taken = design_t::from_table(good->sections, good->numbers);
        const auto     made  = design_t::from_spec({bank_test::octaves<float>(48000.0f), band_fit::edges});
        ASSERT_TRUE(made.has_value());
        EXPECT_EQ(std::memcmp(&taken, &*made, sizeof(design_t)), 0);
        // A word that is no number, a `k` under the kernel's least, and an `a1` that is not its
        // row's.
        auto nan           = *good;
        nan.sections[4].m1 = std::numeric_limits<float>::quiet_NaN();
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(nan.sections, nan.numbers)));
        // A damping and a corner outside the kernel's bounds, each with the held words its own row
        // derives, so that the bound alone refuses it.
        auto                      sharp   = *good;
        const sketch::pair<float> sharply = sketch::two_pole_derived(sharp.sections[2].g, 0.001f);
        sharp.sections[2].k               = 0.001f;
        sharp.sections[2].a1              = sharply[0];
        sharp.sections[2].a2              = sharply[1];
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(sharp.sections, sharp.numbers)));
        auto                      low   = *good;
        const sketch::pair<float> lowly = sketch::two_pole_derived(1e-9f, low.sections[2].k);
        low.sections[2].g               = 1e-9f;
        low.sections[2].a1              = lowly[0];
        low.sections[2].a2              = lowly[1];
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(low.sections, low.numbers)));
        auto wrong = *good;
        wrong.sections[9].a1 *= 1.5f;
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(wrong.sections, wrong.numbers)));
        auto numbers                      = *good;
        numbers.numbers.latency_deviation = -1.0f;
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(numbers.sections, numbers.numbers)));
    }

    TEST(bank, a_table_a_design_views_is_checked_as_one_it_holds) {
        // The same check where the design views its table: 31 bands at three sections, 93 rows, the
        // spoiled row among the last, past where a table held by value ends (60 sections at most).
        using design_t = sketch::filter_bank_design<float, 31, 3>;
        using table_t  = sketch::filter_bank_table<float, 31, 3>;
        static_assert(!design_t::holds_by_value, "a view");
        const auto good = table_t::from_spec({bank_test::third_octaves<float>(48000.0f), band_fit::edges});
        ASSERT_TRUE(good.has_value());
        static table_t kept{};
        kept                 = *good;
        const design_t taken = design_t::from_table(kept.sections, kept.numbers);
        EXPECT_EQ(taken.data(), kept.sections.data()) << "the design views the table it was given";
        EXPECT_EQ(std::memcmp(taken.data(), good->sections.data(), sizeof(good->sections)), 0);

        static table_t spoiled{};
        const auto     rejected = [&](std::size_t row, const char* what) {
            SCOPED_TRACE(what);
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                                     static_cast<void>(design_t::from_table(spoiled.sections, spoiled.numbers)));
            spoiled.sections[row] = good->sections[row];
        };
        spoiled                 = *good;
        spoiled.sections[92].m1 = std::numeric_limits<float>::quiet_NaN();
        rejected(92, "a word that is no number, in the last row");
        const sketch::pair<float> sharply = sketch::two_pole_derived(spoiled.sections[61].g, 0.001f);
        spoiled.sections[61].k            = 0.001f;
        spoiled.sections[61].a1           = sharply[0];
        spoiled.sections[61].a2           = sharply[1];
        rejected(61, "a damping under the kernel's least, in row 61");
        const sketch::pair<float> lowly = sketch::two_pole_derived(1e-9f, spoiled.sections[75].k);
        spoiled.sections[75].g          = 1e-9f;
        spoiled.sections[75].a1         = lowly[0];
        spoiled.sections[75].a2         = lowly[1];
        rejected(75, "a corner under the format's lowest, in row 75");
        spoiled.sections[90].a2 *= 1.5f;
        rejected(90, "a held word that is not its row's, in row 90");
        spoiled.sections[0].a1 *= 1.5f;
        rejected(0, "and in the first row");
        spoiled.numbers.latency_deviation = -1.0f;
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(spoiled.sections, spoiled.numbers)));
        spoiled = *good;
        // And the table as it was is taken again: nothing above left it spoiled.
        static_cast<void>(design_t::from_table(spoiled.sections, spoiled.numbers));
    }

    template <typename S, std::size_t Sections>
    void every_section_made_is_taken() {
        // Lists of eight bands at random: a centre from 1e-5 to 1/2 of the rate and a Q from 1/20 to
        // 200, each evenly spaced by ratio, by either fit. Of the lists the designer makes, how many
        // from_table() would refuse.
        using table_t           = sketch::filter_bank_table<S, 8, Sections>;
        const std::size_t lists = k_board ? 500 : 50000;
        std::uint32_t     seed  = 11;
        const auto        unit  = [&] {
            seed = seed * 1664525u + 1013904223u;
            return static_cast<double>(seed / 256u) / 16777216.0;
        };
        std::size_t made    = 0;
        std::size_t refused = 0;
        for (std::size_t i = 0; i < lists; ++i) {
            // One band's range for the whole list, so that a list is not refused for one band in eight.
            const double                   centre = 1e-5 * std::pow(5e4, unit());
            const double                   q      = 0.05 * std::pow(4e3, unit());
            sketch::filter_bank_spec<S, 8> spec{};
            for (std::size_t b = 0; b < 8; ++b) {
                spec.bands.centre[b] = static_cast<S>(centre * (0.9 + 0.2 * unit()));
                spec.bands.q[b]      = static_cast<S>(q * (0.9 + 0.2 * unit()));
            }
            spec.fit         = (i & 1u) != 0 ? band_fit::edges : band_fit::centre;
            const auto table = table_t::from_spec(spec);
            if (!table.has_value()) {
                continue;
            }
            ++made;
            bool taken = sketch::detail::bank_numbers_accepted(table->numbers);
            for (const sketch::band_section<S>& section : table->sections) {
                taken = taken && sketch::detail::band_section_accepted(section);
            }
            refused += taken ? 0u : 1u;
        }
        std::printf("[ bank ] taken: %s, %lu section(s): of %lu lists of eight bands at random %lu are designed, and "
                    "from_table()'s check refuses %lu of those\n",
                    name_of<S>(), count(Sections), count(lists), count(made), count(refused));
        EXPECT_GT(made, lists / 20) << "the lists are not all refused by the designer";
        EXPECT_EQ(refused, 0u);
    }

    TYPED_TEST(banks_in, a_table_the_designer_makes_is_one_from_table_takes) {
        every_section_made_is_taken<TypeParam, 1>();
        every_section_made_is_taken<TypeParam, 2>();
        every_section_made_is_taken<TypeParam, 3>();
        every_section_made_is_taken<TypeParam, 4>();
    }

    // --- A design across threads --------------------------------------------------------------------

    // A design in ROM: sections that are constants, each row's held words derived from its own g and
    // k in a constant expression (no number here is a designer's, typed in).
    constexpr sketch::band_section<float> constant_row(float g, float k) noexcept {
        const sketch::pair<float> derived = sketch::two_pole_derived(g, k);
        return {g, k, k, derived[0], derived[1]};
    }

    template <std::size_t N>
    constexpr std::array<sketch::band_section<float>, N> constant_rows() noexcept {
        std::array<sketch::band_section<float>, N> rows{};
        float                                      g = 0.002f;
        for (std::size_t i = 0; i < N; ++i) {
            rows[i] = constant_row(g, 0.25f);
            g       = g * 1.25f;
        }
        return rows;
    }

    constexpr std::array<sketch::band_section<float>, 2>  k_two_rows  = constant_rows<2>();
    constexpr std::array<sketch::band_section<float>, 31> k_many_rows = constant_rows<31>();
    constexpr sketch::filter_bank_numbers                 k_no_numbers{};

    constexpr sketch::filter_bank<float, 1, 2> k_small_bank{
        sketch::filter_bank_design<float, 2, 1>::from_table(k_two_rows, k_no_numbers)};
    constexpr sketch::filter_bank<float, 1, 31> k_large_bank{
        sketch::filter_bank_design<float, 31, 1>::from_table(k_many_rows, k_no_numbers)};

    TEST(bank, a_design_from_a_table_is_a_constant_expression) {
        // By value (2 bands, 60 bytes) and by view (31 bands, a table of 640 bytes that is itself a
        // constant): each bank a constant, and each the bank a table taken at run time makes.
        static_assert(sketch::filter_bank_design<float, 2, 1>::holds_by_value, "by value");
        static_assert(!sketch::filter_bank_design<float, 31, 1>::holds_by_value, "a view");
        static_assert(k_small_bank.design().section(1, 0).k > 0.2f, "read in a constant expression");
        static_assert(k_large_bank.design().data() == k_many_rows.data(), "the view is of the constant");

        const std::vector<float> x = bank_test::noise<float>(256, 31);
        catenae::no_workspace    ws{};
        const auto               ran = [&](const auto& bank, std::size_t bands) {
            typename std::decay_t<decltype(bank)>::state st{};
            std::vector<float>                           out(x.size() * bands, 0.0f);
            EXPECT_EQ(bank.run(st, ws, x, out), x.size());
            return out;
        };
        const std::array<sketch::band_section<float>, 2>  two  = constant_rows<2>();
        const std::array<sketch::band_section<float>, 31> many = constant_rows<31>();
        const sketch::filter_bank<float, 1, 2>            small_again{
            sketch::filter_bank_design<float, 2, 1>::from_table(two, k_no_numbers)};
        const sketch::filter_bank<float, 1, 31> large_again{
            sketch::filter_bank_design<float, 31, 1>::from_table(many, k_no_numbers)};
        const std::vector<float> a = ran(k_small_bank, 2);
        const std::vector<float> b = ran(small_again, 2);
        const std::vector<float> c = ran(k_large_bank, 31);
        const std::vector<float> d = ran(large_again, 31);
        bank_test::tally         small{};
        bank_test::tally         large{};
        for (std::size_t i = 0; i < a.size(); ++i) {
            small.add(a[i], b[i]);
        }
        for (std::size_t i = 0; i < c.size(); ++i) {
            large.add(c[i], d[i]);
        }
        EXPECT_EQ(small.differs + small.zero_sign, 0u);
        EXPECT_EQ(large.differs + large.zero_sign, 0u);
        float energy = 0.0f;
        for (const float v : c) {
            energy += v * v;
        }
        EXPECT_GT(energy, 0.0f) << "and it passes a signal";
    }

    TEST(bank, a_table_crosses_a_mailbox_and_a_view_does_not) {
        // The 31 bands at three sections: the design views, so a mailbox refuses it
        // (bank/refusals/bank_mailbox_of_a_view.cpp); the table owns its words and crosses.
        using table_t  = sketch::filter_bank_table<float, 31, 3>;
        using design_t = sketch::filter_bank_design<float, 31, 3>;
        using bank_t   = sketch::filter_bank<float, 1, 31, 3>;
        static_assert(!design_t::holds_by_value && catenae::holds_view<design_t>::value, "a view");
        static_assert(!catenae::holds_view<table_t>::value, "the table owns its words");
        const sketch::filter_bank_spec<float, 31> spec{bank_test::third_octaves<float>(48000.0f), band_fit::edges};
        const auto                                first = table_t::from_spec(spec);
        const auto second = table_t::from_spec({spec.bands.with_q(8.0f), band_fit::centre});
        ASSERT_TRUE(first.has_value() && second.has_value());

        // The audio side keeps the table its bank views.
        static table_t kept{};
        kept = *first;
        bank_t bank(design_t::from_table(kept.sections, kept.numbers));

        static catenae::mailbox<table_t> box;
        box.reset();
        box.post(*second);

        const std::vector<float> x = bank_test::noise<float>(400, 23);
        std::vector<float>       out(400 * 31, 0.0f);
        bank_t::state            st{};
        catenae::no_workspace    ws{};
        ASSERT_EQ(
            bank.run(st, ws, catenae::span<const float>(x.data(), 200), catenae::span<float>(out.data(), 200 * 31)),
            200u);
        // Between calls: the new table is taken into the storage the bank views, and the design
        // made over it again, its numbers the new ones.
        ASSERT_TRUE(box.take([](const table_t& incoming) { kept = incoming; }));
        bank.set_design(design_t::from_table(kept.sections, kept.numbers));
        ASSERT_EQ(bank.run(st, ws, catenae::span<const float>(x.data() + 200, 200),
                           catenae::span<float>(out.data() + 200 * 31, 200 * 31)),
                  200u);

        // The same frames by a bank of each design in turn over one state.
        static table_t a_rows{};
        static table_t b_rows{};
        a_rows = *first;
        b_rows = *second;
        const bank_t       a(design_t::from_table(a_rows.sections, a_rows.numbers));
        const bank_t       b(design_t::from_table(b_rows.sections, b_rows.numbers));
        std::vector<float> want(out.size(), 0.0f);
        bank_t::state      other{};
        ASSERT_EQ(
            a.run(other, ws, catenae::span<const float>(x.data(), 200), catenae::span<float>(want.data(), 200 * 31)),
            200u);
        ASSERT_EQ(b.run(other, ws, catenae::span<const float>(x.data() + 200, 200),
                        catenae::span<float>(want.data() + 200 * 31, 200 * 31)),
                  200u);
        EXPECT_TRUE(catenae_test::bit_equal(out, want));
        std::printf("[ bank ] mailbox: a table of 31 bands at 3 sections in float is %lu bytes and crosses a mailbox; "
                    "the design over it is %lu bytes and views\n",
                    count(sizeof(table_t)), count(sizeof(design_t)));
    }

    // --- The latency and the tails ------------------------------------------------------------------

    /// The group delay of a band's words at `f` cycles per sample, in frames, by its definition: less
    /// the slope of the response's phase against the angle, taken across a step of a 2^24th of `f`
    /// either side, in long double.
    template <typename S>
    long double words_delay(const sketch::band_section<S>* words, std::size_t sections, long double f) {
        const long double               step = f / 16777216.0L;
        const std::complex<long double> up   = bank_test::words_response(words, sections, f + step);
        const std::complex<long double> down = bank_test::words_response(words, sections, f - step);
        return -std::arg(up / down) / (4.0L * bank_test::k_pi * step);
    }

    template <typename S, std::size_t Sections>
    void delays(double rate) {
        using bank_t = sketch::filter_bank<S, 1, 31, Sections>;
        const sketch::filter_bank_spec<S, 31> spec{bank_test::third_octaves<S>(S(rate)), band_fit::edges};
        bank_test::rows_of<S, 31, Sections>   rows{};
        const auto                            bank = bank_test::made_of<bank_t>(spec, rows);
        ASSERT_TRUE(bank.has_value());
        const std::size_t    frames = bank->practical_tail_frames() * 2 + 64;
        const std::vector<S> out    = bank_test::impulse_response(*bank, frames);

        // The words' delay across every band's own pass band, edge to edge, at 2049 frequencies
        // evenly spaced by ratio: a scan 32 times as fine as the designer's, and by the phase's slope
        // where the designer has a closed form. Where it is greatest and least, and at every band's
        // centre and edges, the output's own delay, from its response to one frame of 1.
        constexpr std::size_t k_scan     = 2048;
        long double           least      = std::numeric_limits<long double>::max();
        long double           most       = 0;
        long double           most_at    = 0;
        long double           least_at   = 0;
        std::size_t           most_band  = 0;
        std::size_t           least_band = 0;
        long double           spot_least = std::numeric_limits<long double>::max();
        long double           spot_most  = 0;
        long double           lowest     = 0;
        long double           highest    = 0;
        long double           apart      = 0;
        for (std::size_t b = 0; b < 31; ++b) {
            const std::array<long double, 2> edge = bank_test::edges_of(spec.bands.centre[b], spec.bands.q[b]);
            const bank_test::band_form       form = bank_test::form_of(spec.bands.centre[b], spec.bands.q[b], spec.fit);
            const sketch::band_section<S>* const words = &bank->design().section(b, 0);
            for (std::size_t i = 0; i <= k_scan; ++i) {
                const long double f =
                    edge[0]
                    * std::pow(edge[1] / edge[0], static_cast<long double>(i) / static_cast<long double>(k_scan));
                const long double delay = words_delay(words, Sections, f);
                if (delay < least) {
                    least      = delay;
                    least_at   = f;
                    least_band = b;
                }
                if (delay > most) {
                    most      = delay;
                    most_at   = f;
                    most_band = b;
                }
            }
            // The band's own centre, where its gain is 1: the tangent's, not the list's.
            const long double                middle = std::atan(form.g0) / bank_test::k_pi;
            const std::array<long double, 3> points = {middle, edge[0], edge[1]};
            for (std::size_t i = 0; i < 3; ++i) {
                const long double delay     = bank_test::transform_at(out, 31, b, points[i]).delay();
                const long double words_say = words_delay(words, Sections, points[i]);
                const long double off       = std::fabs(delay - words_say) / words_say;
                apart                       = off > apart ? off : apart;
                spot_least                  = delay < spot_least ? delay : spot_least;
                spot_most                   = delay > spot_most ? delay : spot_most;
                if (b == 0 && i == 0) {
                    lowest = delay;
                }
                if (b == 30 && i == 0) {
                    highest = delay;
                }
            }
        }
        const long double            out_most  = bank_test::transform_at(out, 31, most_band, most_at).delay();
        const long double            out_least = bank_test::transform_at(out, 31, least_band, least_at).delay();
        const catenae::stage_latency latency   = bank->latency();
        const long double low = static_cast<long double>(latency.nominal) - static_cast<long double>(latency.deviation);
        const long double high =
            static_cast<long double>(latency.nominal) + static_cast<long double>(latency.deviation);
        std::printf("[ bank ] latency: 31 third-octave bands at %.0f Hz, %s, %lu section(s): stated %.2f +- %.2f "
                    "frames, %.3f to %.3f; the words' delay across each band's pass band, 2049 frequencies a band, "
                    "%.3f (band %lu, %.2f Hz) to %.3f (band %lu, %.3f Hz), where the output's own is %.3f and %.3f; "
                    "the output's at the bands' centres and edges %.3f to %.3f frames, the 20 Hz band's centre %.1f "
                    "and the 20 kHz band's %.3f, within %.2g of the words' as a fraction; the greatest delay in a "
                    "pass band is %.4f of the greatest at a centre or an edge\n",
                    rate, name_of<S>(), count(Sections), static_cast<double>(latency.nominal),
                    static_cast<double>(latency.deviation), plain(low), plain(high), plain(least), count(least_band),
                    plain(least_at) * rate, plain(most), count(most_band), plain(most_at) * rate, plain(out_least),
                    plain(out_most), plain(spot_least), plain(spot_most), plain(lowest), plain(highest), plain(apart),
                    plain(most / spot_most));
        // The stated span is the scan's, each end within a 2000th of itself: that covers the
        // designer's coarser scan, its float arithmetic and the two float numbers that carry the span.
        const long double slack_low  = least / 2000.0L;
        const long double slack_high = most / 2000.0L;
        EXPECT_NEAR(plain(low), plain(least), plain(slack_low));
        EXPECT_NEAR(plain(high), plain(most), plain(slack_high));
        // No delay in a pass band, by the words or measured on the output, is outside the stated
        // span by more than that.
        EXPECT_GE(plain(spot_least), plain(low - slack_low));
        EXPECT_LE(plain(spot_most), plain(high + slack_high));
        EXPECT_NEAR(plain(out_most), plain(most), plain(slack_high));
        EXPECT_NEAR(plain(out_least), plain(least), plain(slack_low));
        EXPECT_LT(plain(apart), sizeof(S) == 4 ? 2e-3 : 1e-5) << "the output's delay is the words'";
    }

    BANK_HOSTED_TEST(bank, the_latency_spans_the_bands_group_delays) {
        delays<double, 1>(48000.0);
        delays<double, 2>(48000.0);
        delays<double, 3>(48000.0);
        delays<double, 4>(48000.0);
        delays<float, 1>(48000.0);
        delays<float, 3>(48000.0);
        delays<double, 1>(96000.0);
    }

    template <typename S, std::size_t Sections>
    void tails(double rate, bool run_exact) {
        using bank_t = sketch::filter_bank<S, 1, 31, Sections>;
        const sketch::filter_bank_spec<S, 31> spec{bank_test::third_octaves<S>(S(rate)), band_fit::edges};
        bank_test::rows_of<S, 31, Sections>   rows{};
        const auto                            bank = bank_test::made_of<bank_t>(spec, rows);
        ASSERT_TRUE(bank.has_value());
        const std::size_t practical = bank->practical_tail_frames();
        const std::size_t exact     = bank->tail_frames();

        // The 20 Hz band's impulse response: the last frame it stands within 60 dB and within
        // 120 dB of its largest.
        const std::vector<S> out  = bank_test::impulse_response(*bank, practical + 64);
        long double          peak = 0;
        for (std::size_t n = 0; n < practical + 64; ++n) {
            const long double v = std::fabs(static_cast<long double>(out[n * 31]));
            peak                = v > peak ? v : peak;
        }
        std::size_t to_60  = 0;
        std::size_t to_120 = 0;
        for (std::size_t n = 0; n < practical + 64; ++n) {
            const long double v = std::fabs(static_cast<long double>(out[n * 31]));
            if (v > peak * 1e-3L) {
                to_60 = n + 1;
            }
            if (v > peak * 1e-6L) {
                to_120 = n + 1;
            }
        }
        std::printf("[ bank ] tail: 31 third-octave bands at %.0f Hz, %s, %lu section(s): practical tail %lu frames "
                    "(%.2f s), exact tail %lu frames (%.1f s), residue %.3g; the 20 Hz band's impulse response is "
                    "last within 60 dB of its largest at frame %lu (%.2f s) and within 120 dB at frame %lu (%.2f s)\n",
                    rate, name_of<S>(), count(Sections), count(practical), static_cast<double>(practical) / rate,
                    count(exact), static_cast<double>(exact) / rate,
                    plain(bank_test::residue_of(bank->flush_residue())), count(to_60),
                    static_cast<double>(to_60) / rate, count(to_120), static_cast<double>(to_120) / rate);
        EXPECT_LE(to_120, practical) << "the practical tail covers 120 dB of the slowest band";

        // The practical tail in the contract's own sense: a full-scale tone at the slowest band's
        // centre, long enough to settle, then silence; the last frame at which any band's output
        // stands above a millionth of full scale, counted from the tone's end.
        {
            const bank_test::band_form form = bank_test::form_of(spec.bands.centre[0], spec.bands.q[0], spec.fit);
            const long double          f    = std::atan(form.g0) / bank_test::k_pi;
            const std::size_t          on   = 2 * practical;
            std::vector<S>             x(on + practical + 64, S{0});
            for (std::size_t n = 0; n < on; ++n) {
                x[n] = static_cast<S>(std::sin(2.0L * bank_test::k_pi * f * static_cast<long double>(n)));
            }
            std::vector<S>         y(x.size() * 31, S{0});
            typename bank_t::state st{};
            catenae::no_workspace  ws{};
            ASSERT_EQ(bank->run(st, ws, x, y), x.size());
            std::size_t last = 0;
            for (std::size_t n = on; n < x.size(); ++n) {
                for (std::size_t b = 0; b < 31; ++b) {
                    if (std::fabs(static_cast<long double>(y[n * 31 + b])) > 1e-6L) {
                        last = n - on + 1;
                    }
                }
            }
            std::printf("[ bank ] tail:   after a full-scale tone at the 20 Hz band's centre, %lu frames long, an "
                        "output is last above 1e-6 of full scale %lu frames into the silence (%.2f s): %.3f of the "
                        "practical tail\n",
                        count(on), count(last), static_cast<double>(last) / rate,
                        static_cast<double>(last) / static_cast<double>(practical));
            EXPECT_LE(last, practical) << "the practical tail covers a full-scale tone's ring-down to -120 dB";
            EXPECT_GT(last, practical / 4) << "and is not many times it";
        }

        if (!run_exact) {
            return;
        }
        // A loud input, then silence for the exact tail: what is left is within the residue.
        const std::size_t loud = 4096;
        std::vector<S>    x    = bank_test::noise<S>(loud, 29);
        for (S& v : x) {
            v *= S(1000);
        }
        std::vector<S>         y(loud * 31, S{0});
        typename bank_t::state st{};
        catenae::no_workspace  ws{};
        ASSERT_EQ(bank->run(st, ws, x, y), loud);
        const std::size_t chunk = 4096;
        std::vector<S>    zeros(chunk, S{0});
        std::vector<S>    quiet(chunk * 31, S{0});
        for (std::size_t done = 0; done < exact;) {
            const std::size_t n = exact - done < chunk ? exact - done : chunk;
            ASSERT_EQ(
                bank->run(st, ws, catenae::span<const S>(zeros.data(), n), catenae::span<S>(quiet.data(), n * 31)), n);
            done += n;
        }
        long double left = 0;
        ASSERT_EQ(bank->run(st, ws, zeros, quiet), chunk);
        for (const S v : quiet) {
            const long double a = std::fabs(static_cast<long double>(v));
            left                = a > left ? a : left;
        }
        std::printf("[ bank ] tail:   after the exact tail the largest output over %lu frames more is %.3g\n",
                    count(chunk), plain(left));
        EXPECT_LE(left, bank_test::residue_of(bank->flush_residue()));
    }

    BANK_HOSTED_TEST(bank, the_tails_cover_the_slowest_band) {
        tails<float, 1>(48000.0, true);
        tails<float, 2>(48000.0, false);
        tails<float, 3>(48000.0, true);
        tails<double, 1>(48000.0, true);
        tails<double, 3>(48000.0, false);
        tails<float, 1>(96000.0, false);
        tails<float, 3>(96000.0, false);
    }

} // namespace
