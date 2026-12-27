// Copyright 2026 Timothy Place

/// @file test_band_meter.cpp
/// @brief `sketch::band_meter`: the analyzer contract and `catenae::tap` over it, its levels against
/// the bank's own output weighted by the header's formula, bit for bit, and what it reads of a
/// tone, of white and of pink noise, and how it rises and decays, against closed forms.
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
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#if defined(__x86_64__) && defined(__SSE__)
#include <xmmintrin.h>
#endif

#include "bank_support.h"
#include "catenae/analyzer_traits.h"
#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/mailbox.h"
#include "catenae/pink_noise.h"
#include "catenae/tap.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "sketch/band_meter.h"

namespace {

    using bank_test::count;
    using bank_test::name_of;
    using bank_test::plain;
    using sketch::band_fit;
    using sketch::meter_channels;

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

    /// The 1 kHz band of the 31 third-octave bands.
    constexpr std::size_t k_1k = 17;

    template <typename S>
    sketch::band_meter_spec<S, 31> third_octave_spec(S rate, S time_constant_frames) {
        return {{bank_test::third_octaves<S>(rate), band_fit::edges}, time_constant_frames};
    }

    /// Runs `in` through an analyzer in calls of the sizes given, keeping every result.
    template <typename Meter>
    std::vector<typename Meter::result_type> results_of(const Meter& meter, typename Meter::state& st,
                                                        const std::vector<typename Meter::input_port::value_type>& in,
                                                        const std::vector<std::size_t>& sizes) {
        const std::size_t                        ch = Meter::input_port::channels;
        std::vector<typename Meter::result_type> out;
        std::uint32_t                            seen = meter.results_ready(st);
        std::size_t                              at   = 0;
        const auto                               call = [&](std::size_t n) {
            meter.analyze(st, catenae::span<const typename Meter::input_port::value_type>(in.data() + at * ch, n * ch));
            at += n;
            if (meter.results_ready(st) != seen) {
                seen = meter.results_ready(st);
                out.push_back(meter.result(st));
            }
        };
        for (const std::size_t n : sizes) {
            call(n);
        }
        return out;
    }

    /// A tone of `amplitude` at `f` cycles per sample, `frames` frames from phase 0 at frame `from`.
    template <typename S>
    std::vector<S> tone(long double f, long double amplitude, std::size_t frames, std::size_t from = 0) {
        std::vector<S> out(frames);
        for (std::size_t n = 0; n < frames; ++n) {
            const long double turns = std::fmod(f * static_cast<long double>(from + n), 1.0L);
            out[n]                  = static_cast<S>(amplitude * std::sin(2.0L * bank_test::k_pi * turns));
        }
        return out;
    }

    // --- The contract -------------------------------------------------------------------------------

    TEST(meter, the_analyzer_contract_forms_and_tap_holds_it) {
        using small_t = sketch::band_meter<float, 2, 10>;
        using large_t = sketch::band_meter<float, 2, 31, 3>;
        using sum_t   = sketch::band_meter<double, 2, 10, 1, 64, meter_channels::summed>;
        static_assert(catenae::analyzer_traits<small_t>::opted_in && catenae::analyzer_traits<small_t>::rests_at_zero,
                      "an analyzer, at rest at zero");
        static_assert(catenae::analyzer_traits<large_t>::opted_in && catenae::analyzer_traits<sum_t>::opted_in,
                      "at every size and in both readings");
        static_assert(small_t::hop_frames == 480 && small_t::window_frames == 480, "a result every hop");
        static_assert(std::is_same<small_t::result_type, std::array<float, 20>>::value, "a level a band and a channel");
        static_assert(std::is_same<sum_t::result_type, std::array<double, 10>>::value, "a level a band");
        static_assert(sizeof(small_t) <= catenae::max_configuration_bytes
                          && sizeof(large_t) <= catenae::max_configuration_bytes,
                      "within the bytes the tap over it may be");
        static_assert(!catenae::holds_view<small_t>::value && catenae::holds_view<large_t>::value,
                      "a meter whose bank's design views says so");
        using small_tap = catenae::tap<2, small_t>;
        using large_tap = catenae::tap<2, large_t>;
        static_assert(!catenae::holds_view<small_tap>::value && catenae::holds_view<large_tap>::value,
                      "and so does the tap over it");
        static_assert(catenae::stage_traits<small_tap>::opted_in && catenae::stage_traits<large_tap>::opted_in,
                      "the tap is a stage");
        static_assert(std::is_same<small_tap::design_type, small_t::design_type>::value,
                      "the tap takes the meter's design surface");

        const auto small = small_t::from_spec({{bank_test::octaves<float>(48000.0f), band_fit::edges}, 6000.0f});
        ASSERT_TRUE(small.has_value());
        const small_tap a{*small};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(a));
        EXPECT_TRUE(catenae_test::counts_are_exact(a));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(a, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(a));

        static bank_test::rows_of<float, 31, 3> rows{};
        const auto large = large_t::from_spec(third_octave_spec<float>(48000.0f, 6000.0f), rows);
        ASSERT_TRUE(large.has_value());
        const large_tap b{*large};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(b));
        EXPECT_TRUE(catenae_test::counts_are_exact(b));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(b, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(b));
        std::printf("[ bank ] meter contract: tap over a meter of 10 bands (%lu bytes, by value) and of 31 bands at 3 "
                    "sections (%lu bytes, a view): the harness's four checks pass\n",
                    count(sizeof(small_tap)), count(sizeof(large_tap)));
    }

    TEST(meter, under_tap_in_a_chain_the_signal_passes_bit_for_bit) {
        using meter_t    = sketch::band_meter<float, 2, 10, 1, 64>;
        const auto meter = meter_t::from_spec({{bank_test::octaves<float>(48000.0f), band_fit::edges}, 6000.0f});
        ASSERT_TRUE(meter.has_value());
        const auto path = catenae::gain<float, 2>{0.5f, 0} | catenae::tap{*meter};
        using path_t    = decltype(path);
        auto memory     = std::make_unique<catenae::memory_of<path_t>>();
        path.reset(memory->state);
        const std::size_t        frames = 64 * 20;
        const std::vector<float> in     = bank_test::noise<float>(2 * frames, 31);
        std::vector<float>       halved(in.size());
        for (std::size_t i = 0; i < in.size(); ++i) {
            halved[i] = in[i] * 0.5f;
        }
        // The meter alone over the halved signal, a result every 64 frames.
        meter_t::state                          alone{};
        const std::vector<meter_t::result_type> want =
            results_of(*meter, alone, halved, std::vector<std::size_t>(20, 64));
        ASSERT_EQ(want.size(), 20u);

        std::vector<float> out(in.size(), 0.0f);
        std::size_t        next = 0;
        for (std::size_t at = 0; at < frames; at += 64) {
            static_cast<void>(path.process(*memory, catenae::span<const float>(in.data() + at * 2, 128),
                                           catenae::span<float>(out.data() + at * 2, 128)));
            const auto& tap_state = path_t::stage_state<1>(memory->state);
            const auto& tap       = path.stage<1>();
            ASSERT_EQ(tap.results_ready(tap_state), next + 1);
            EXPECT_EQ(std::memcmp(tap.result(tap_state).data(), want[next].data(), sizeof(meter_t::result_type)), 0)
                << "result " << next;
            ++next;
        }
        // What leaves the chain is the halved signal, bit for bit: the tap wrote nothing of its own.
        EXPECT_EQ(std::memcmp(out.data(), halved.data(), out.size() * sizeof(float)), 0);
    }

    // --- The levels are the bank's bands, time weighted ---------------------------------------------

    template <typename S>
    class meters_in : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(meters_in, formats, );

    TYPED_TEST(meters_in, its_levels_are_the_banks_bands_weighted_bit_for_bit) {
        using S                        = TypeParam;
        constexpr std::size_t bands    = 10;
        constexpr std::size_t sections = 2;
        constexpr std::size_t ch       = 2;
        constexpr std::size_t hop      = 48;
        using each_t                   = sketch::band_meter<S, ch, bands, sections, hop>;
        using sum_t                    = sketch::band_meter<S, ch, bands, sections, hop, meter_channels::summed>;
        using bank_t                   = sketch::filter_bank<S, ch, bands, sections>;
        const sketch::band_meter_spec<S, bands> fast{{bank_test::octaves<S>(S(48000)), band_fit::edges}, S(600)};
        const sketch::band_meter_spec<S, bands> slow = fast.with_time_constant_frames(S(4800));
        bank_test::rows_of<S, bands, sections>  rows{};
        const auto                              each  = bank_test::made_of<each_t>(fast, rows);
        const auto                              sum   = bank_test::made_of<sum_t>(fast, rows);
        const auto                              later = bank_test::made_of<each_t>(slow, rows);
        const auto                              bank  = bank_test::made_of<bank_t>(fast.bank, rows);
        ASSERT_TRUE(each.has_value() && sum.has_value() && later.has_value() && bank.has_value());

        const std::size_t    frames = hop * 40;
        const std::size_t    change = hop * 25 + 7; // the design changes between two calls, mid hop
        const std::vector<S> in     = bank_test::noise<S>(frames * ch, 37);

        // The bank's own output, and the header's formula over it, in S.
        std::vector<S>         banded(frames * bands * ch, S{0});
        typename bank_t::state bank_state{};
        catenae::no_workspace  ws{};
        ASSERT_EQ(bank->run(bank_state, ws, in, banded), frames);
        std::vector<std::array<S, bands * ch>> want_each;
        std::vector<std::array<S, bands>>      want_sum;
        std::array<S, bands * ch>              level{};
        for (std::size_t f = 0; f < frames; ++f) {
            const S a = f < change ? each->design().coefficient() : later->design().coefficient();
            for (std::size_t i = 0; i < bands * ch; ++i) {
                const S y = banded[f * bands * ch + i];
                level[i] += (y * y - level[i]) * a;
            }
            if ((f + 1) % hop == 0) {
                want_each.push_back(level);
                std::array<S, bands> summed{};
                for (std::size_t b = 0; b < bands; ++b) {
                    summed[b] = level[b * ch] + level[b * ch + 1];
                }
                want_sum.push_back(summed);
            }
        }

        // The meter over the same frames, split at random and at the change.
        for (const std::uint32_t seed : {1u, 2u, 3u}) {
            // No call longer than a hop, so that none passes two results.
            std::vector<std::size_t> first  = catenae_test::splits(change, seed * 16, seed);
            std::vector<std::size_t> second = catenae_test::splits(frames - change, seed * 16, seed + 9);
            each_t                   meter  = *each;
            typename each_t::state   st{};
            std::vector<typename each_t::result_type> got = results_of(meter, st, in, first);
            meter.set_design(later->design());
            const std::vector<S> rest(in.begin() + static_cast<std::ptrdiff_t>(change * ch), in.end());
            for (const auto& r : results_of(meter, st, rest, second)) {
                got.push_back(r);
            }
            ASSERT_EQ(got.size(), want_each.size());
            ASSERT_EQ(meter.results_ready(st), 40u);
            for (std::size_t r = 0; r < got.size(); ++r) {
                EXPECT_EQ(std::memcmp(got[r].data(), want_each[r].data(), sizeof(got[r])), 0)
                    << "result " << r << ", split " << seed;
            }
        }
        // Summed over the channels, with the first design throughout the first 25 hops.
        typename sum_t::state st{};
        const std::vector<S>  head(in.begin(), in.begin() + static_cast<std::ptrdiff_t>(hop * 25 * ch));
        const std::vector<typename sum_t::result_type> got =
            results_of(*sum, st, head, catenae_test::splits(hop * 25, hop, 5));
        ASSERT_EQ(got.size(), 25u);
        for (std::size_t r = 0; r < got.size(); ++r) {
            EXPECT_EQ(std::memcmp(got[r].data(), want_sum[r].data(), sizeof(got[r])), 0) << "summed result " << r;
        }
    }

    // --- What it reads ------------------------------------------------------------------------------

    TEST(meter, a_tone_at_a_band_s_centre_reads_half_its_amplitude_squared) {
        // The 31 third-octave bands at 48 kHz, time weighting F: a tone of amplitude 0.5 at 1 kHz,
        // read after 3 s. The 1 kHz band reads 0.125, -9.03 dB; its neighbours read the band-pass's
        // gain at 1 kHz below that.
        const auto over = [](auto sections_tag) {
            constexpr std::size_t sections = decltype(sections_tag)::value;
            using meter_t                  = sketch::band_meter<double, 1, 31, sections, 480>;
            static bank_test::rows_of<double, 31, sections> rows{};
            const auto spec  = third_octave_spec<double>(48000.0, sketch::time_weighting_fast<double>(48000.0));
            const auto meter = meter_t::from_spec(spec, rows);
            ASSERT_TRUE(meter.has_value());
            const long double         f      = bank_test::wide(spec.bank.bands.centre[k_1k]);
            const std::size_t         frames = 48000 * 3;
            const std::vector<double> x      = tone<double>(f, 0.5L, frames);
            typename meter_t::state   st{};
            meter->analyze(st, x);
            const auto&       got   = meter->result(st);
            const long double here  = bank_test::power_db(bank_test::wide(got[k_1k]));
            long double       worst = 0;
            for (const std::size_t b : {k_1k - 2, k_1k - 1, k_1k, k_1k + 1, k_1k + 2}) {
                const bank_test::band_form form =
                    bank_test::form_of(spec.bank.bands.centre[b], spec.bank.bands.q[b], band_fit::edges);
                const long double want =
                    bank_test::power_db(0.125L) + bank_test::db(bank_test::butterworth_gain(form, sections, f));
                const long double off = std::fabs(bank_test::power_db(bank_test::wide(got[b])) - want);
                worst                 = off > worst ? off : worst;
            }
            std::printf("[ bank ] tone: %lu section(s): a tone of amplitude 0.5 at 1 kHz reads %.4f dB in the 1 kHz "
                        "band (-9.0309 is half its amplitude squared), %+.3f and %+.3f dB of that in the bands "
                        "either side; the five bands about it within %.4f dB of the closed form\n",
                        count(sections), plain(here), plain(bank_test::power_db(bank_test::wide(got[k_1k - 1])) - here),
                        plain(bank_test::power_db(bank_test::wide(got[k_1k + 1])) - here), plain(worst));
            EXPECT_LT(worst, 0.01L);
            EXPECT_EQ(meter_t::decibels(got[k_1k]), catenae::detail::power_db(got[k_1k]));
        };
        over(std::integral_constant<std::size_t, 1>{});
        if (!k_board) {
            over(std::integral_constant<std::size_t, 2>{});
            over(std::integral_constant<std::size_t, 3>{});
        }
        EXPECT_EQ((sketch::band_meter<float, 1, 10>::decibels(1.0f)), 0.0f);
        EXPECT_NEAR(static_cast<double>(sketch::band_meter<float, 1, 10>::decibels(0.5f)), -3.0103, 1e-4);
        EXPECT_TRUE(std::isinf(sketch::band_meter<float, 1, 10>::decibels(0.0f)));
    }

    /// The mean of every result of a meter over `x` after the first `skip` frames.
    template <typename Meter>
    std::array<long double, 31> mean_reading(const Meter& meter, const std::vector<double>& x, std::size_t skip) {
        typename Meter::state       st{};
        std::array<long double, 31> sum{};
        std::size_t                 taken = 0;
        const std::size_t           hop   = Meter::hop_frames;
        for (std::size_t at = 0; at + hop <= x.size(); at += hop) {
            meter.analyze(st, catenae::span<const double>(x.data() + at, hop));
            if (at >= skip) {
                const auto& r = meter.result(st);
                for (std::size_t b = 0; b < 31; ++b) {
                    sum[b] += static_cast<long double>(r[b]);
                }
                ++taken;
            }
        }
        for (long double& v : sum) {
            v /= static_cast<long double>(taken);
        }
        return sum;
    }

    BANK_HOSTED_TEST(meter, white_noise_reads_each_band_s_own_noise_bandwidth) {
        // 60 s of white noise, uniform in [-1, 1), its mean square 1/3; time weighting S; the
        // results averaged from 5 s on. A band reads the mean square times the sum of its impulse
        // response's squares; against a brick wall between its edges it reads more by the
        // Butterworth's noise bandwidth, (pi / 2N) / sin(pi / 2N) in the warped frequency.
        const std::size_t         frames = 48000 * 60;
        const std::vector<double> x      = bank_test::noise<double>(frames, 41);
        long double               square = 0;
        for (const double v : x) {
            square += static_cast<long double>(v) * static_cast<long double>(v);
        }
        square /= static_cast<long double>(frames);
        const auto over = [&](auto sections_tag) {
            constexpr std::size_t sections = decltype(sections_tag)::value;
            using meter_t                  = sketch::band_meter<double, 1, 31, sections, 480>;
            using bank_t                   = sketch::filter_bank<double, 1, 31, sections>;
            static bank_test::rows_of<double, 31, sections> rows{};
            const auto spec  = third_octave_spec<double>(48000.0, sketch::time_weighting_slow<double>(48000.0));
            const auto meter = meter_t::from_spec(spec, rows);
            const auto bank  = bank_t::from_spec(spec.bank, rows);
            ASSERT_TRUE(meter.has_value() && bank.has_value());
            const std::array<long double, 31> got = mean_reading(*meter, x, 48000 * 5);
            // Each band's sum of squares, from the bank's impulse response.
            const std::size_t         length     = bank->practical_tail_frames() + 64;
            const std::vector<double> h          = bank_test::impulse_response(*bank, length);
            long double               worst_all  = 0;
            long double               worst_high = 0;
            for (std::size_t b = 0; b < 31; ++b) {
                long double energy = 0;
                for (std::size_t n = 0; n < length; ++n) {
                    energy += static_cast<long double>(h[n * 31 + b]) * static_cast<long double>(h[n * 31 + b]);
                }
                const long double off = std::fabs(bank_test::power_db(got[b] / (square * energy)));
                worst_all             = off > worst_all ? off : worst_all;
                if (b >= 7) {
                    worst_high = off > worst_high ? off : worst_high;
                }
            }
            const std::array<long double, 2> edge =
                bank_test::edges_of(spec.bank.bands.centre[k_1k], spec.bank.bands.q[k_1k]);
            const long double wall = square * 2.0L * (edge[1] - edge[0]);
            const long double n2   = bank_test::k_pi / (2.0L * static_cast<long double>(sections));
            std::printf("[ bank ] white: %lu section(s): each band within %.3f dB of the noise's mean square times its "
                        "impulse response's energy (%.3f dB from 100 Hz up); the 1 kHz band reads %+.3f dB of a "
                        "brick wall between its edges, the Butterworth's noise bandwidth being %+.3f dB\n",
                        count(sections), plain(worst_all), plain(worst_high),
                        plain(bank_test::power_db(got[k_1k] / wall)), plain(bank_test::power_db(n2 / std::sin(n2))));
            EXPECT_LT(worst_high, 0.5L);
            EXPECT_LT(worst_all, 1.5L);
            EXPECT_NEAR(plain(bank_test::power_db(got[k_1k] / wall)), plain(bank_test::power_db(n2 / std::sin(n2))),
                        0.3);
        };
        over(std::integral_constant<std::size_t, 1>{});
        over(std::integral_constant<std::size_t, 2>{});
        over(std::integral_constant<std::size_t, 3>{});
    }

    BANK_HOSTED_TEST(meter, pink_noise_reads_the_same_in_every_band) {
        // 120 s of catenae's pink noise: a third-octave band of any centre holds the same power.
        using pink_t    = catenae::pink_noise<double, 1>;
        const auto pink = pink_t::from_spec(catenae::pink_noise_spec{});
        ASSERT_TRUE(pink.has_value());
        const std::size_t   frames = 48000 * 120;
        std::vector<double> x(frames, 0.0);
        pink_t::state       ps{};
        pink->reset(ps);
        pink->generate(ps, x);
        const auto over = [&](auto sections_tag) {
            constexpr std::size_t sections = decltype(sections_tag)::value;
            using meter_t                  = sketch::band_meter<double, 1, 31, sections, 480>;
            static bank_test::rows_of<double, 31, sections> rows{};
            const auto                                      meter = meter_t::from_spec(
                third_octave_spec<double>(48000.0, sketch::time_weighting_slow<double>(48000.0)), rows);
            ASSERT_TRUE(meter.has_value());
            const std::array<long double, 31> got = mean_reading(*meter, x, 48000 * 5);
            // From the 50 Hz band to the 10 kHz band: bands 4 to 27.
            long double least = std::numeric_limits<long double>::max();
            long double most  = 0;
            for (std::size_t b = 4; b <= 27; ++b) {
                least = got[b] < least ? got[b] : least;
                most  = got[b] > most ? got[b] : most;
            }
            std::printf("[ bank ] pink: %lu section(s): the 24 bands from 50 Hz to 10 kHz read within %.3f dB of each "
                        "other (the 20 Hz band %+.3f dB and the 20 kHz band %+.3f dB of the 1 kHz band)\n",
                        count(sections), plain(bank_test::power_db(most / least)),
                        plain(bank_test::power_db(got[0] / got[k_1k])),
                        plain(bank_test::power_db(got[30] / got[k_1k])));
            EXPECT_LT(bank_test::power_db(most / least), 1.5L);
        };
        over(std::integral_constant<std::size_t, 1>{});
        over(std::integral_constant<std::size_t, 3>{});
    }

    // --- How it rises and decays --------------------------------------------------------------------

    /// A one-band meter at 1 kHz, a third of an octave wide, at `rate`, with the time constant given:
    /// a tone at its centre from frame 0 for ten time constants, then silence for five. Its reading
    /// against `(1 - exp(-t / T)) / 2` rising and `exp(-t / T) / 2` falling.
    template <typename S>
    void ballistics(const char* name, double rate, double seconds) {
        constexpr std::size_t hop = 48;
        using meter_t             = sketch::band_meter<S, 1, 1, 1, hop>;
        const S    t              = S(seconds * rate);
        const S    f              = S(1000.0 / rate);
        const auto meter = meter_t::from_spec({{sketch::normalized_bands<S, 1>{{f}, {S(4.318)}}, band_fit::centre}, t});
        ASSERT_TRUE(meter.has_value());
        const std::size_t tau = static_cast<std::size_t>(seconds * rate);
        const std::size_t on  = tau * 10 / hop * hop;
        const std::size_t off = tau * 5 / hop * hop;
        std::vector<S>    x   = tone<S>(static_cast<long double>(f), 1.0L, on);
        x.resize(on + off, S{0});
        typename meter_t::state                          st{};
        const std::vector<typename meter_t::result_type> got =
            results_of(*meter, st, x, std::vector<std::size_t>((on + off) / hop, hop));
        const auto        at   = [&](std::size_t frame) { return static_cast<long double>(got[frame / hop - 1][0]); };
        const long double time = static_cast<long double>(tau);
        // The band's own delay at its centre, (1 + g^2) / (k g) frames: the tone reaches the level
        // that late.
        const long double g     = std::tan(bank_test::k_pi * static_cast<long double>(f));
        const long double delay = (1.0L + g * g) * 4.318L / g;
        long double       rise  = 0;
        long double       late  = 0;
        long double       fall  = 0;
        for (const long double part : {0.5L, 1.0L, 2.0L, 4.0L}) {
            const std::size_t frame = static_cast<std::size_t>(part * time) / hop * hop;
            const long double want  = 0.5L * (1.0L - std::exp(-static_cast<long double>(frame) / time));
            const long double miss  = std::fabs(bank_test::power_db(at(frame) / want));
            rise                    = miss > rise ? miss : rise;
            const long double then  = 0.5L * (1.0L - std::exp(-(static_cast<long double>(frame) - delay) / time));
            const long double away  = std::fabs(bank_test::power_db(at(frame) / then));
            late                    = away > late ? away : late;
        }
        const long double top = at(on);
        for (const long double part : {0.5L, 1.0L, 2.0L, 4.0L}) {
            const std::size_t frame = static_cast<std::size_t>(part * time) / hop * hop;
            const long double want  = top * std::exp(-static_cast<long double>(frame) / time);
            const long double miss  = std::fabs(bank_test::power_db(at(on + frame) / want));
            fall                    = miss > fall ? miss : fall;
        }
        // The first result from which every later one, to the tone's end, is within 0.1 dB of the last.
        std::size_t settled = 0;
        for (std::size_t r = 0; r < on / hop; ++r) {
            if (std::fabs(bank_test::power_db(static_cast<long double>(got[r][0]) / top)) > 0.1L) {
                settled = (r + 2) * hop;
            }
        }
        const long double one = bank_test::power_db(at(on + tau / hop * hop) / top);
        std::printf("[ bank ] ballistics: %s (%.3f s) at %.0f Hz, %s: rising within %.4f dB of (1 - exp(-t/T))/2 at "
                    "T/2, T, 2T and 4T, and within %.4f dB of it %.0f frames late, the band's own delay; falling "
                    "within %.4f dB of exp(-t/T) there, %.3f dB a time constant; within 0.1 dB of its final reading "
                    "%.3f s after the tone starts; the final reading %.4f dB\n",
                    name, seconds, rate, name_of<S>(), plain(rise), plain(late), plain(delay), plain(fall), plain(one),
                    static_cast<double>(settled) / rate, plain(bank_test::power_db(top)));
        EXPECT_LT(rise, 0.2L);
        EXPECT_LT(late, 0.05L);
        EXPECT_LT(fall, 0.1L);
        EXPECT_NEAR(plain(bank_test::power_db(top)), -3.0103, 0.05);
    }

    TEST(meter, f_and_s_rise_and_decay_as_an_exponential_does) {
        ballistics<double>("F", 48000.0, 0.125);
        ballistics<float>("F", 48000.0, 0.125);
        if (!k_board) {
            ballistics<double>("S", 48000.0, 1.0);
            ballistics<float>("S", 48000.0, 1.0);
            ballistics<float>("S", 96000.0, 1.0);
            ballistics<float>("S", 192000.0, 1.0);
            ballistics<double>("S", 192000.0, 1.0);
        }
    }

    BANK_HOSTED_TEST(meter, a_quiet_tone_in_float_reads_as_a_loud_one_does) {
        // Float's step is relative, so a tone 120 dB down settles where a full-scale one does, less
        // 120 dB: time weighting S at 192 kHz, the longest time constant in frames of those named.
        constexpr std::size_t hop = 480;
        using meter_t             = sketch::band_meter<float, 1, 1, 1, hop>;
        const float f             = 1000.0f / 192000.0f;
        const auto  meter =
            meter_t::from_spec({{sketch::normalized_bands<float, 1>{{f}, {4.318f}}, band_fit::centre}, 192000.0f});
        ASSERT_TRUE(meter.has_value());
        const std::size_t frames = 192000 * 10;
        long double       loud   = 0;
        long double       quiet  = 0;
        for (const long double amplitude : {1.0L, 1e-6L}) {
            const std::vector<float> x = tone<float>(static_cast<long double>(f), amplitude, frames);
            meter_t::state           st{};
            meter->analyze(st, x);
            (amplitude > 0.5L ? loud : quiet) = bank_test::power_db(static_cast<long double>(meter->result(st)[0]));
        }
        std::printf("[ bank ] dead band: S at 192 kHz in float after 10 s: a tone of amplitude 1 reads %.4f dB and "
                    "one of 1e-6 reads %.4f dB, %.4f dB apart less 120\n",
                    plain(loud), plain(quiet), plain(loud - quiet - 120.0L));
        EXPECT_NEAR(plain(loud), -3.0103, 0.05);
        EXPECT_NEAR(plain(loud - quiet), 120.0, 0.01);
    }

    /// A meter of one band at 1 kHz at 48 kHz with a time constant of `frames`, under a tone of
    /// `amplitude` at its centre for eight time constants and then silence for one: how far its
    /// reading at the tone's end is from `amplitude^2 / 2 (1 - exp(-8))`, in dB, and how far its
    /// fall over the silence is from 10 log10(e) dB a time constant.
    template <typename S>
    std::array<double, 2> long_average(double frames, double amplitude) {
        constexpr std::size_t hop = 480;
        using meter_t             = sketch::band_meter<S, 1, 1, 1, hop>;
        const S    f              = S(1000.0 / 48000.0);
        const auto meter =
            meter_t::from_spec({{sketch::normalized_bands<S, 1>{{f}, {S(4.318)}}, band_fit::centre}, S(frames)});
        EXPECT_TRUE(meter.has_value());
        if (!meter.has_value()) {
            return {1e9, 1e9};
        }
        // The tone has a period of 48 frames, so a buffer of 4800 is the same buffer every time.
        constexpr std::size_t piece = 4800;
        std::vector<S>        x(piece, S{0});
        for (std::size_t n = 0; n < piece; ++n) {
            x[n] =
                static_cast<S>(amplitude * std::sin(2.0 * 3.14159265358979323846 * static_cast<double>(n % 48) / 48.0));
        }
        const std::size_t       on  = static_cast<std::size_t>(8.0 * frames) / piece * piece;
        const std::size_t       off = static_cast<std::size_t>(frames) / piece * piece;
        typename meter_t::state st{};
        for (std::size_t n = 0; n < on; n += piece) {
            meter->analyze(st, x);
        }
        const double top = static_cast<double>(bank_test::power_db(static_cast<long double>(meter->result(st)[0])));
        const double want =
            10.0 * std::log10(amplitude * amplitude / 2.0 * (1.0 - std::exp(-static_cast<double>(on) / frames)));
        const std::vector<S> silence(piece, S{0});
        for (std::size_t n = 0; n < off; n += piece) {
            meter->analyze(st, silence);
        }
        const double fell =
            top - static_cast<double>(bank_test::power_db(static_cast<long double>(meter->result(st)[0])));
        const double due = 10.0 * std::log10(std::exp(1.0)) * static_cast<double>(off) / frames;
        return {top - want, (fell - due) * frames / static_cast<double>(off)};
    }

    /// The meter's step alone, `m += (y^2 - m) a` in float, with a coefficient the meter refuses: the
    /// same tone's squares straight into the average, with no band ahead of it. The same two
    /// distances.
    std::array<double, 2> step_alone(double frames, double amplitude) {
        const float           a = static_cast<float>(-std::expm1(-1.0 / frames));
        std::array<float, 48> square{};
        for (std::size_t n = 0; n < 48; ++n) {
            const float v =
                static_cast<float>(amplitude * std::sin(2.0 * 3.14159265358979323846 * static_cast<double>(n) / 48.0));
            square[n] = v * v;
        }
        const std::size_t on  = static_cast<std::size_t>(8.0 * frames) / 48 * 48;
        const std::size_t off = static_cast<std::size_t>(frames) / 48 * 48;
        float             m   = 0.0f;
        for (std::size_t n = 0; n < on; n += 48) {
            for (std::size_t i = 0; i < 48; ++i) {
                m += (square[i] - m) * a;
            }
        }
        const double top = 10.0 * std::log10(static_cast<double>(m));
        const double want =
            10.0 * std::log10(amplitude * amplitude / 2.0 * (1.0 - std::exp(-static_cast<double>(on) / frames)));
        for (std::size_t n = 0; n < off; ++n) {
            m += (0.0f - m) * a;
        }
        const double fell = top - 10.0 * std::log10(static_cast<double>(m));
        const double due  = 10.0 * std::log10(std::exp(1.0)) * static_cast<double>(off) / frames;
        return {top - want, (fell - due) * frames / static_cast<double>(off)};
    }

    BANK_HOSTED_TEST(meter, a_long_time_constant_in_float_is_right_to_its_bound) {
        // Float steps a level by about 1 / T of itself a frame, and past 2^20 frames the step is
        // under sixteen of the level's last places: the reading wanders and the fall is no longer
        // exp(-t / T). A tone whose square moves, as this one's does, dithers the step; the test after
        // this one holds the worst, a square that does not. To the bound the meter is measured; past it the meter
        // refuses, and the step alone is measured, with the coefficient it would have had.
        const std::array<double, 3> amplitudes = {1.0, 0.5, 0.3};
        const auto                  worst_of   = [&](double frames, bool in_meter, bool in_float) {
            std::array<double, 2> worst{};
            for (const double amplitude : amplitudes) {
                const std::array<double, 2> got = !in_meter  ? step_alone(frames, amplitude)
                                                                     : in_float ? long_average<float>(frames, amplitude)
                                                                                : long_average<double>(frames, amplitude);
                worst[0] = std::fabs(got[0]) > std::fabs(worst[0]) ? got[0] : worst[0];
                worst[1] = std::fabs(got[1]) > std::fabs(worst[1]) ? got[1] : worst[1];
            }
            std::printf("[ bank ] long: %s, a time constant of %.0f frames (%.1f s at 48 kHz), %s: after eight "
                                                              "time constants of a tone of amplitude 1, 0.5 or 0.3 the reading is at most %+.4f dB from "
                                                              "(1 - exp(-8)) of its mean square, and it then falls %+.4f dB a time constant from "
                                                              "exp(-t/T)'s 4.3429\n",
                        in_float ? "float" : "double", frames, frames / 48000.0,
                        in_meter ? "the meter" : "the step alone, which the meter refuses", worst[0], worst[1]);
            return worst;
        };
        const std::array<double, 2> s_192 = worst_of(192000.0, true, true);
        const std::array<double, 2> half  = worst_of(524288.0, true, true);
        const std::array<double, 2> bound = worst_of(1048576.0, true, true);
        const std::array<double, 2> wide  = worst_of(1048576.0, true, false);
        for (const std::array<double, 2>& got : {s_192, half, bound}) {
            EXPECT_LT(std::fabs(got[0]), 0.05) << "to the bound a float reading of this tone is within 0.05 dB";
            EXPECT_LT(std::fabs(got[1]), 0.01) << "and its fall within 0.01 dB a time constant";
        }
        EXPECT_LT(std::fabs(wide[0]), 0.001);
        EXPECT_LT(std::fabs(wide[1]), 0.001);
        // The step alone at the bound agrees with the meter there, so it stands for the meter past it.
        const std::array<double, 2> alone = worst_of(1048576.0, false, true);
        EXPECT_LT(std::fabs(alone[0]), 0.05);
        EXPECT_LT(std::fabs(alone[1]), 0.01);
        const std::array<double, 2> four    = worst_of(4194304.0, false, true);
        const std::array<double, 2> sixteen = worst_of(16777216.0, false, true);
        EXPECT_GT(std::fabs(four[1]), 0.05) << "four times the bound: the fall is off by more than 0.05 dB";
        EXPECT_GT(std::fabs(sixteen[1]), 1.0) << "sixteen times: by more than 1 dB a time constant";
    }

    /// A level's step alone, `m += (y^2 - m) a`, from `from` to where it moves no more under a constant
    /// square, over that square, in dB: what the dead band leaves.
    double stuck(float a, float square, float from) {
        float m = from;
        for (float was = from + 1.0f; bank_test::bits_of(was) != bank_test::bits_of(m);) {
            was = m;
            m += (square - m) * a;
        }
        return 10.0 * std::log10(static_cast<double>(m) / static_cast<double>(square));
    }

    BANK_HOSTED_TEST(meter, a_level_stops_short_of_a_steady_square_by_its_dead_band) {
        // A level moves by (y^2 - m) a, and by nothing where that is under half its last place: with a
        // square that does not move it stops short by up to half a last place over a, T 2^-24 of itself.
        // The step alone, over 256 squares of an octave from 0.25 to 0.5, from nothing and from four times
        // the square; and the meter, on a tone at a quarter of the rate and an eighth of a turn, whose
        // square is the same every frame.
        using meter_f = sketch::band_meter<float, 1, 1, 1, 4096>;
        using meter_d = sketch::band_meter<double, 1, 1, 1, 4096>;
        for (const double frames : {48000.0, 524288.0, 1048576.0}) {
            const auto a = meter_f::design_type::coefficient_of(static_cast<float>(frames));
            ASSERT_TRUE(a.has_value());
            const double band = frames / 16777216.0;
            const double low  = 10.0 * std::log10(1.0 + band);
            const double high = -10.0 * std::log10(1.0 - band);
            double       rose = 0.0;
            double       fell = 0.0;
            for (int i = 0; i < 256; ++i) {
                // An odd last place, so that no square is one a level reaches by an even step.
                const float square = 0.25f * (1.0f + static_cast<float>(i) / 256.0f) + 0x1p-24f;
                rose               = std::min(rose, stuck(*a, square, 0.0f));
                fell               = std::max(fell, stuck(*a, square, 4.0f * square));
            }
            std::printf("[ bank ] dead band: a time constant of %.0f frames in float: a level that rose to a steady "
                        "square stops up to %.4f dB low and one that fell to it %.4f dB high; half a last place "
                        "over the step is %.4f and %.4f\n",
                        frames, rose, fell, low, high);
            EXPECT_GT(rose, -low * 1.001) << "no further than half a last place over the step";
            EXPECT_LT(fell, high * 1.001);
            EXPECT_LT(rose, -low * 0.9) << "and near to it";
            EXPECT_GT(fell, high * 0.9);
            // The meter: float beside double, after ten time constants.
            const sketch::filter_bank_spec<float, 1>  one_f{{{0.25f}, {4.3334f}}, band_fit::centre};
            const sketch::filter_bank_spec<double, 1> one_d{{{0.25}, {4.3334}}, band_fit::centre};
            const auto in_float  = meter_f::from_spec({one_f, static_cast<float>(frames)});
            const auto in_double = meter_d::from_spec({one_d, frames});
            ASSERT_TRUE(in_float.has_value() && in_double.has_value());
            double worst = 0.0;
            for (const double peak : {0.7, 0.735}) {
                std::vector<float>  x(4096);
                std::vector<double> y(4096);
                const double        side = peak * std::sqrt(0.5);
                for (std::size_t n = 0; n < x.size(); ++n) {
                    // sin(pi n / 2 + pi / 4) times the peak: a value and its negative, two and two.
                    y[n] = (n / 2) % 2 == 0 ? side : -side;
                    x[n] = static_cast<float>(y[n]);
                }
                meter_f::state f{};
                meter_d::state d{};
                for (double n = 0.0; n < 10.0 * frames; n += 4096.0) {
                    in_float->analyze(f, x);
                    in_double->analyze(d, y);
                }
                const double apart =
                    10.0 * std::log10(static_cast<double>(in_float->result(f)[0]) / in_double->result(d)[0]);
                worst = std::fabs(apart) > std::fabs(worst) ? apart : worst;
            }
            std::printf("[ bank ] dead band: the same through the meter, a tone at a quarter of the rate: float "
                        "reads %+.4f dB from double\n",
                        worst);
            EXPECT_LT(worst, -low * 0.5) << "the dead band shows";
            EXPECT_GT(worst, -low * 1.05) << "and is no wider than it is said to be";
        }
    }

    // --- What it refuses, and what is not a number --------------------------------------------------

    TEST(meter, a_time_constant_that_is_none_is_refused) {
        using meter_t = sketch::band_meter<float, 1, 10>;
        const sketch::filter_bank_spec<float, 10> bank{bank_test::octaves<float>(48000.0f), band_fit::edges};
        const auto                                status_of = [&](float frames) {
            const auto made = meter_t::from_spec({bank, frames});
            return made.has_value() ? 0 : static_cast<int>(made.error());
        };
        EXPECT_EQ(status_of(6000.0f), 0);
        EXPECT_EQ(status_of(1.0f), 0);
        EXPECT_EQ(status_of(0.0f), static_cast<int>(catenae::status::invalid_argument));
        EXPECT_EQ(status_of(-5.0f), static_cast<int>(catenae::status::invalid_argument));
        EXPECT_EQ(status_of(std::numeric_limits<float>::infinity()),
                  static_cast<int>(catenae::status::invalid_argument));
        EXPECT_EQ(status_of(std::numeric_limits<float>::quiet_NaN()),
                  static_cast<int>(catenae::status::invalid_argument));
        EXPECT_EQ(status_of(0.5f), static_cast<int>(catenae::status::out_of_range));
        // And just under a frame, whose coefficient is the shortest's to a last place.
        EXPECT_EQ(status_of(std::nextafter(1.0f, 0.0f)), static_cast<int>(catenae::status::out_of_range));
        // The longest: 2^(digits - 4) frames of the format, 2^20 in float and 2^49 in double, and
        // nothing above it.
        using design_f = meter_t::design_type;
        using design_d = sketch::band_meter<double, 1, 10>::design_type;
        EXPECT_EQ(bank_test::bits_of(design_f::longest_time_constant_frames), bank_test::bits_of(1048576.0f))
            << "2^20 frames in float";
        EXPECT_EQ(bank_test::bits_of(design_d::longest_time_constant_frames), bank_test::bits_of(562949953421312.0))
            << "2^49 frames in double";
        EXPECT_EQ(status_of(1048576.0f), 0);
        EXPECT_EQ(status_of(std::nextafter(1048576.0f, 2e6f)), static_cast<int>(catenae::status::out_of_range));
        EXPECT_EQ(status_of(4.0e6f), static_cast<int>(catenae::status::out_of_range));
        EXPECT_EQ(status_of(16777216.0f), static_cast<int>(catenae::status::out_of_range));
        EXPECT_EQ(status_of(std::numeric_limits<float>::max()), static_cast<int>(catenae::status::out_of_range));
        EXPECT_TRUE(design_d::coefficient_of(562949953421312.0).has_value());
        const auto past_double = design_d::coefficient_of(std::nextafter(562949953421312.0, 1e16));
        ASSERT_FALSE(past_double.has_value());
        EXPECT_EQ(static_cast<int>(past_double.error()), static_cast<int>(catenae::status::out_of_range));
        // The bank's refusal is the meter's.
        const auto past =
            sketch::band_meter<float, 1, 31>::design_type::spec_type{bank_test::refused_at_the_top<float>(), 6000.0f};
        static bank_test::rows_of<float, 31, 1> rows{};
        const auto                              refused = sketch::band_meter<float, 1, 31>::from_spec(past, rows);
        ASSERT_FALSE(refused.has_value());
        EXPECT_EQ(static_cast<int>(refused.error()), static_cast<int>(catenae::status::out_of_range));
        // The coefficient is 1 - exp(-1 / T).
        const auto made = meter_t::from_spec({bank, 6000.0f});
        ASSERT_TRUE(made.has_value());
        EXPECT_NEAR(static_cast<double>(made->design().coefficient()), 1.0 - std::exp(-1.0 / 6000.0), 1e-10);
        const auto in_double = sketch::band_meter<double, 1, 10>::design_type::coefficient_of(6000.0);
        ASSERT_TRUE(in_double.has_value());
        EXPECT_NEAR(*in_double, -std::expm1(-1.0 / 6000.0), 1e-18);
        // The largest coefficient from_table() takes is the shortest time constant's, one frame's, and a
        // few of its last places over it, since another maths library may round that one up: a level is
        // stepped by no other a spec could not have given.
        const auto bank_design = made->design().bank();
        const auto shortest    = design_f::coefficient_of(1.0f);
        ASSERT_TRUE(shortest.has_value());
        EXPECT_NEAR(static_cast<double>(*shortest), 0.6321205588285577, 1e-7);
        EXPECT_EQ(bank_test::bits_of(design_f::from_table(bank_design, *shortest).coefficient()),
                  bank_test::bits_of(*shortest));
        const float above = std::nextafter(std::nextafter(*shortest, 1.0f), 1.0f);
        EXPECT_EQ(bank_test::bits_of(design_f::from_table(bank_design, above).coefficient()),
                  bank_test::bits_of(above));
        const auto shortest_d = design_d::coefficient_of(1.0);
        ASSERT_TRUE(shortest_d.has_value());
        const auto wide_bank = sketch::band_meter<double, 1, 10>::from_spec({});
        ASSERT_TRUE(wide_bank.has_value());
        EXPECT_EQ(bank_test::bits_of(design_d::from_table(wide_bank->design().bank(), *shortest_d).coefficient()),
                  bank_test::bits_of(*shortest_d));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_d::from_table(wide_bank->design().bank(), 0.6321206)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_f::from_table(bank_design, 0.633f)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_f::from_table(bank_design, 1.0f)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(meter_t::design_type::from_table(bank_design, 0.0f)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(meter_t::design_type::from_table(bank_design, 1.5f)));
        CATENAE_EXPECT_CHECK(
            catenae::check::table_rejected,
            static_cast<void>(meter_t::design_type::from_table(bank_design, std::numeric_limits<float>::quiet_NaN())));
        // The least coefficient from_table() takes is the longest time constant's: that one's own is
        // taken, and the one of twice the length is not.
        const auto longest = design_f::coefficient_of(1048576.0f);
        ASSERT_TRUE(longest.has_value());
        EXPECT_EQ(bank_test::bits_of(design_f::from_table(bank_design, *longest).coefficient()),
                  bank_test::bits_of(*longest));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_f::from_table(bank_design, 0.5f / 1048576.0f)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_f::from_table(bank_design, std::numeric_limits<float>::min())));
        // A default spec is made: the default bank read with the F weighting at 48 kHz.
        const auto plain = meter_t::from_spec({});
        ASSERT_TRUE(plain.has_value());
        EXPECT_EQ(bank_test::bits_of(plain->design().coefficient()), bank_test::bits_of(made->design().coefficient()));
        EXPECT_EQ(sketch::time_weighting_fast<float>(48000), 6000.0f);
        EXPECT_EQ(sketch::time_weighting_slow<double>(44100.0), 44100.0);
    }

    TEST(meter, an_input_that_is_not_a_number_stays_in_the_reading_until_a_reset) {
        using meter_t    = sketch::band_meter<float, 1, 10, 1, 16>;
        const auto meter = meter_t::from_spec({{bank_test::octaves<float>(48000.0f), band_fit::edges}, 600.0f});
        ASSERT_TRUE(meter.has_value());
        std::vector<float> x = bank_test::noise<float>(64, 43);
        x[20]                = std::numeric_limits<float>::quiet_NaN();
        meter_t::state st{};
        meter->analyze(st, x);
        for (const float v : meter->result(st)) {
            EXPECT_TRUE(std::isnan(v));
        }
        st    = meter_t::state{};
        x[20] = 0.0f;
        meter->analyze(st, x);
        for (const float v : meter->result(st)) {
            EXPECT_TRUE(std::isfinite(v));
        }
    }

#if defined(__x86_64__) && defined(__SSE__)
    TEST(meter, a_level_that_would_be_subnormal_reads_zero_where_nothing_flushes) {
        // On a thread that neither flushes a subnormal result to zero nor reads a subnormal operand
        // as zero, a level steps down until its step rounds to nothing and would stand there, a
        // subnormal that never reaches 0: the meter takes a level below the smallest normal value
        // as 0 at each whole hop. The thread's two bits are cleared here and put back.
        using meter_t = sketch::band_meter<float, 1, 1, 1, 16>;
        const auto meter =
            meter_t::from_spec({{sketch::normalized_bands<float, 1>{{0.25f}, {0.5f}}, band_fit::centre}, 16.0f});
        ASSERT_TRUE(meter.has_value());
        std::vector<float> x = tone<float>(0.25L, 1.0L, 64);
        x.resize(64 + 16 * 2000, 0.0f);
        const unsigned int before = _mm_getcsr();
        _mm_setcsr(before & ~0x8040u);
        meter_t::state st{};
        meter->analyze(st, catenae::span<const float>(x.data(), 64));
        const std::uint64_t loud = bank_test::bits_of(meter->result(st)[0]);
        meter->analyze(st, catenae::span<const float>(x.data() + 64, x.size() - 64));
        const std::uint64_t quiet = bank_test::bits_of(meter->result(st)[0]);
        _mm_setcsr(before);
        EXPECT_GT(loud, 0x3C000000u) << "the tone read above 1/128";
        EXPECT_EQ(quiet, 0u) << "and silence reads exactly 0";
    }

    TEST(meter, a_split_changes_no_result_where_nothing_flushes) {
        // The floor is taken at each whole hop and never where a call ends, so no result depends on how
        // a caller splits its input, on a thread that flushes and on one that does not. A band of Q 20
        // at a hundredth of the rate, which rings for tens of thousands of frames, under a time
        // constant of 16 frames, so that the level follows the ring down through the bottom of the
        // format over hundreds of results: with the floor at a call's end the two splits below differed
        // there.
        using meter_t = sketch::band_meter<float, 1, 1, 1, 16>;
        const auto meter =
            meter_t::from_spec({{sketch::normalized_bands<float, 1>{{0.01f}, {20.0f}}, band_fit::centre}, 16.0f});
        ASSERT_TRUE(meter.has_value());
        std::vector<float> x = tone<float>(0.01L, 1.0L, 64);
        x.resize(64 + 16 * 6000, 0.0f);
        const std::size_t        frames = x.size();
        std::vector<std::size_t> sevens(frames / 7, 7);
        sevens.push_back(frames % 7);
        const float least = std::numeric_limits<float>::min();
        struct outcome {
            std::size_t results;
            std::size_t differ;
            std::size_t low;       // results above 0 and under 64 times the smallest normal value
            std::size_t subnormal; // results above 0 and under the smallest normal value
        };
        const auto compare = [&] {
            meter_t::state                          a{};
            meter_t::state                          b{};
            const std::vector<meter_t::result_type> split = results_of(*meter, a, x, sevens);
            const std::vector<meter_t::result_type> hops =
                results_of(*meter, b, x, std::vector<std::size_t>(frames / 16, 16));
            EXPECT_EQ(split.size(), hops.size());
            outcome o{hops.size(), 0, 0, 0};
            for (std::size_t r = 0; r < hops.size() && r < split.size(); ++r) {
                const std::uint64_t bits = bank_test::bits_of(hops[r][0]);
                o.differ += bits != bank_test::bits_of(split[r][0]) ? 1u : 0u;
                // Read by their bits: a thread that flushes compares a subnormal as 0.
                o.subnormal += bits > 0 && bits < bank_test::bits_of(least) ? 1u : 0u;
                o.low += bits > 0 && bits < bank_test::bits_of(least * 64.0f) ? 1u : 0u;
            }
            return o;
        };
        const outcome      flushed = compare();
        const unsigned int before  = _mm_getcsr();
        _mm_setcsr(before & ~0x8040u);
        const outcome bare = compare();
        _mm_setcsr(before);
        std::printf("[ bank ] split: a level falling through the bottom of float, %lu results, a hop at a time "
                    "against seven frames at a time: on a thread that flushes %lu differ and on one that does not %lu; "
                    "%lu of the latter's results are above 0 and under 64 times the smallest normal value, and %lu are "
                    "subnormal\n",
                    count(bare.results), count(flushed.differ), count(bare.differ), count(bare.low),
                    count(bare.subnormal));
        EXPECT_EQ(flushed.differ, 0u) << "where the thread flushes no result depends on the split";
        EXPECT_EQ(bare.differ, 0u) << "and where it does not, none does";
        EXPECT_GT(bare.low, 0u) << "a level passed the bottom of the format, or the test says nothing";
        EXPECT_EQ(bare.subnormal, 0u) << "no result is subnormal";
    }
#endif

    TEST(meter, a_table_design_crosses_threads_as_the_bank_s_table_and_a_coefficient) {
        // A meter whose bank's design views cannot be posted (bank/refusals/bank_mailbox_of_a_view.cpp);
        // its bank's table and its coefficient can, and the meter is made again over them.
        using meter_t  = sketch::band_meter<float, 2, 31, 3>;
        using table_t  = sketch::filter_bank_table<float, 31, 3>;
        using design_t = meter_t::design_type;
        static_assert(!catenae::holds_view<table_t>::value && catenae::holds_view<design_t>::value, "as the bank's");
        const auto table = table_t::from_spec({bank_test::third_octaves<float>(48000.0f), band_fit::edges});
        ASSERT_TRUE(table.has_value());
        static table_t kept{};
        kept         = *table;
        const auto a = design_t::coefficient_of(48000.0f);
        ASSERT_TRUE(a.has_value());
        const design_t design = design_t::from_table(design_t::bank_type::from_table(kept.sections, kept.numbers), *a);
        static bank_test::rows_of<float, 31, 3> rows{};
        const auto direct = meter_t::from_spec(third_octave_spec<float>(48000.0f, 48000.0f), rows);
        ASSERT_TRUE(direct.has_value());
        EXPECT_EQ(std::memcmp(design.bank().data(), direct->design().bank().data(), sizeof(rows)), 0);
        EXPECT_EQ(bank_test::bits_of(design.coefficient()), bank_test::bits_of(direct->design().coefficient()));
    }

} // namespace
