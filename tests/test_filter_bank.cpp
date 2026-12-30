/// @file test_filter_bank.cpp
/// @brief The filter bank as a stage, in both forms: its ports, what a state holds, a band against
/// `svf` of the same words and against the closed form, the pins, a design set, the numbers it
/// reports and a chain's flush, a chain and a multiband that hold one, a value that is not finite,
/// silence, and the audit level's checks (include/catenae/filter_bank.h).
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
#include <string>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/band_sum.h"
#include "catenae/chain.h"
#include "catenae/each_band.h"
#include "catenae/gain.h"
#include "catenae/multiband.h"
#include "catenae/named.h"
#include "catenae/splits_into_bands.h"
#include "catenae/svf.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/floating_point.h"
#include "catenae_test/harness.h"
#include "filter_bank_fingerprints.h"
#include "filter_bank_support.h"

namespace {

    using filter_bank_support::asked_for;
    using filter_bank_support::band_fit;
    using filter_bank_support::band_form;
    using filter_bank_support::band_section;
    using filter_bank_support::bits_of;
    using filter_bank_support::count;
    using filter_bank_support::decibels;
    using filter_bank_support::design_for;
    using filter_bank_support::differing;
    using filter_bank_support::edges_of;
    using filter_bank_support::emulated;
    using filter_bank_support::filter_bank;
    using filter_bank_support::filter_bank_design;
    using filter_bank_support::filter_bank_numbers;
    using filter_bank_support::filter_bank_spec;
    using filter_bank_support::filter_of;
    using filter_bank_support::form_of;
    using filter_bank_support::impulse_of;
    using filter_bank_support::name_of;
    using filter_bank_support::noise_of;
    using filter_bank_support::octaves;
    using filter_bank_support::one_band;
    using filter_bank_support::place;
    using filter_bank_support::redesign;
    using filter_bank_support::response_of;
    using filter_bank_support::rig;
    using filter_bank_support::rows_of;
    using filter_bank_support::shape;
    using filter_bank_support::sized;
    using filter_bank_support::spec_at;
    using filter_bank_support::third_octaves;
    using filter_bank_support::vocoder;

    struct analyzer_name; ///< what a chain finds a bank by

    template <typename S>
    class filter_bank_stage : public ::testing::Test {};
    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(filter_bank_stage, formats, );

    /// Shapes of one format: a design held, and on a host one that views and one of four sections.
    template <typename Shape>
    class filter_bank_shapes : public ::testing::Test {};
#if defined(CATENAE_TEST_EMULATED)
    // A board's image holds a bank's code and the harness's for each.
    using shapes = ::testing::Types<shape<float, 2, 10, 1>, shape<float, 1, 31, 3>, shape<double, 1, 3, 2>>;
#else
    using shapes = ::testing::Types<shape<float, 1, 1, 1>, shape<double, 1, 1, 1>, shape<float, 2, 10, 1>,
                                    shape<double, 2, 10, 1>, shape<float, 1, 10, 3>, shape<float, 2, 24, 1>,
                                    shape<double, 1, 24, 2>, shape<float, 1, 31, 3>, shape<double, 1, 31, 3>,
                                    shape<float, 2, 31, 2>, shape<float, 3, 2, 4>>;
#endif
    TYPED_TEST_SUITE(filter_bank_shapes, shapes, );


    // --- What it is ------------------------------------------------------------------------------

    /// What a type promises of either form at a shape.
    template <typename Shape, typename Stage>
    constexpr bool is_a_bank() {
        using sample = typename Shape::sample;
        using traits = catenae::stage_traits<Stage>;
        static_assert(traits::opted_in && traits::is_frame_synchronous && !traits::is_in_place, "1:1, out of place");
        static_assert(!traits::has_exact_latency, "a recursion's latency is not exact");
        static_assert(std::is_same<typename Stage::input_port, catenae::port<sample, Shape::ch>>::value, "in");
        static_assert(std::is_same<typename Stage::output_port, catenae::port<sample, Shape::wide>>::value,
                      "every band's channels side by side");
        static_assert(std::is_same<typename Stage::workspace, catenae::no_workspace>::value, "no workspace");
        static_assert(Stage::bands == Shape::bands && Stage::sections == Shape::sections, "its counts");
        static_assert(sizeof(Stage) <= catenae::max_configuration_bytes, "within a configuration");
        static_assert(std::is_trivially_copyable<Stage>::value, "storage");
        static_assert(catenae::holds_view<Stage>::value != Shape::filter::holds_by_value, "a view says so");
        return true;
    }

    // @relation(CAT-FILTER-BANK-001, CAT-FILTER-BANK-003, scope=function)
    TYPED_TEST(filter_bank_shapes, WhatAFormIs) {
        using sample = typename TypeParam::sample;
        static_assert(is_a_bank<TypeParam, typename TypeParam::steps>(), "the static form");
        static_assert(is_a_bank<TypeParam, typename TypeParam::ramps>(), "the moving form");
        using steps_state             = typename TypeParam::steps::state;
        using ramps_state             = typename TypeParam::ramps::state;
        constexpr std::size_t memory  = 2 * sizeof(sample) * TypeParam::count * TypeParam::ch;
        constexpr std::size_t words   = 8 * sizeof(sample) * TypeParam::count;
        constexpr std::size_t counter = sizeof(sample) == 8 ? 8 : 4; // the count, and a double's alignment
        static_assert(sizeof(steps_state) == memory, "two values a section a channel");
        static_assert(sizeof(ramps_state) == memory + words + counter, "eight words a section more, and a count");
        static_assert(TypeParam::steps::rests_at_zero, "at rest at zero");
        static_assert(!catenae::stage_traits<typename TypeParam::ramps>::rests_at_zero, "it writes its own reset");
        SUCCEED();
    }

    // What a float image holds and computes in, by type; that it links no software double, and its audio
    // path no maths library, is the link gate's (link_gate.FilterBankImageHasNoSoftwareDouble).
    //
    // @relation(CAT-FILTER-BANK-024, scope=function)
    TEST(filter_bank, AFloatBankIsFloatThroughout) {
        using design = filter_bank_design<float, 10, 2>;
        using ramps  = catenae::ramped_filter_bank_design<float, 10, 2>;
        static_assert(std::is_same<filter_bank_spec<float, 10>::real, float>::value, "a float spec");
        static_assert(std::is_same<design::real, float>::value, "a float designer");
        static_assert(std::is_same<decltype(catenae::filter_bank_highest_edge<float>), const float>::value, "its edge");
        static_assert(std::is_same<decltype(filter_bank_numbers::nominal_latency), float>::value, "float numbers");
        static_assert(sizeof(design) == 20 * sizeof(band_section<float>) + sizeof(filter_bank_numbers), "float words");
        static_assert(sizeof(ramps) == sizeof(design) + sizeof(std::uint32_t), "and a length");
        static_assert(sizeof(filter_bank<float, 2, 10, 2, redesign::ramps>::state) == 20 * 12 * sizeof(float) + 4,
                      "four values and eight words a section, in float, and a count");
        SUCCEED();
    }

    // Reset from any storage, exact counts, the arrival numbers and any split.
    //
    // @relation(CAT-FILTER-BANK-002, scope=function)
    TYPED_TEST(filter_bank_shapes, MeetsTheStageContract) {
        using sample     = typename TypeParam::sample;
        const auto meets = [](const auto& stage) {
            // Fewer frames on a board, whose memory the harness's buffers of 62 channels would pass.
            EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, sized<std::size_t>(1000, 300)));
            EXPECT_TRUE(catenae_test::counts_are_exact(stage, sized<std::size_t>(2000, 300)));
            EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage, sized<std::size_t>(1500, 300)));
        };
        typename TypeParam::rows rows{};
        const auto               filter = filter_of<sample, TypeParam::bands, TypeParam::sections>(
            spec_at<sample, TypeParam::bands>(place::list), rows);
        meets(typename TypeParam::steps(filter));
        meets(typename TypeParam::ramps(filter, 64));
    }


    // --- The frames ------------------------------------------------------------------------------

    /// One frame of one section, written again from Simper's equations and `svf.h`'s order.
    template <typename S>
    S section_by_hand(const band_section<S>& w, std::array<S, 2>& ic, S x) {
        const S v3 = x - ic[1];
        const S v1 = w.a1 * ic[0] + w.a2 * v3;
        const S v2 = ic[1] + w.g * v1;
        ic[0]      = S(2) * v1 - ic[0];
        ic[1]      = S(2) * v2 - ic[1];
        return w.m1 * v1;
    }

    // Every value of the output and of the memory, in the place the header gives it, against a bank worked by
    // hand; and the second design from the next frame over the memory the first left.
    //
    // @relation(CAT-FILTER-BANK-001, CAT-FILTER-BANK-005, CAT-FILTER-BANK-008, scope=function)
    TYPED_TEST(filter_bank_shapes, IsEachBandWorkedByHand) {
        using sample                   = typename TypeParam::sample;
        constexpr std::size_t ch       = TypeParam::ch;
        constexpr std::size_t sections = TypeParam::sections;
        const auto            of       = [](place where, typename TypeParam::rows& rows) -> typename TypeParam::filter {
            return filter_of<sample, TypeParam::bands, sections>(spec_at<sample, TypeParam::bands>(where), rows);
        };
        typename TypeParam::rows storage_a{};
        typename TypeParam::rows storage_b{};
        const auto               a = of(place::list, storage_a);
        const auto               b = of(place::sharp, storage_b);

        rig<typename TypeParam::steps>                           mine(a);
        std::array<std::array<sample, 2>, TypeParam::count * ch> ic{};
        const std::vector<sample>                                in    = noise_of<sample>(2 * 211 * ch, 11);
        std::size_t                                              wrong = 0;
        for (const auto* design : {&a, &b}) {
            const bool          second = design == &b;
            std::vector<sample> piece(in.begin() + (second ? 211 * static_cast<std::ptrdiff_t>(ch) : 0),
                                      in.begin() + (second ? 422 : 211) * static_cast<std::ptrdiff_t>(ch));
            mine.set(*design);
            const std::vector<sample> out = mine.run(piece);
            for (std::size_t f = 0; f < 211; ++f) {
                for (std::size_t band = 0; band < TypeParam::bands; ++band) {
                    for (std::size_t c = 0; c < ch; ++c) {
                        sample v = piece[f * ch + c];
                        for (std::size_t s = 0; s < sections; ++s) {
                            v = section_by_hand(design->section(band, s), ic[(band * ch + c) * sections + s], v);
                        }
                        wrong += differing(v, out[f * TypeParam::wide + band * ch + c]);
                    }
                }
            }
            // A band, then a channel, then a section: one run of pairs.
            static_assert(sizeof(ic) == sizeof(mine.st.ic), "as many bytes");
            EXPECT_EQ(std::memcmp(&ic, &mine.st.ic, sizeof(ic)), 0);
        }
        EXPECT_EQ(wrong, 0U);
    }

    /// The band of the sections from the one at `words`, through `svf` of the same words: a stage of one
    /// section after another, each from a table of `{g, k, 0, m1, 0}`.
    template <typename S>
    std::vector<S> through_svf(const band_section<S>* words, std::size_t sections, std::vector<S> x) {
        using stage = catenae::svf<S, 1, 1>;
        for (std::size_t s = 0; s < sections; ++s) {
            typename catenae::svf_design<S, 1>::table_type rows{};
            rows[0] = {words[s].g, words[s].k, S(0), words[s].m1, S(0)};
            const stage           one(catenae::svf_design<S, 1>::from_table(rows, catenae::svf_numbers{}, 0));
            typename stage::state st{};
            catenae::no_workspace ws{};
            one.reset(st);
            std::vector<S> y(x.size());
            EXPECT_EQ(one.run(st, ws, catenae::span<const S>(x), catenae::span<S>(y)), x.size());
            x = y;
        }
        return x;
    }

    /// Every band of `spec` against `svf`: under noise the same bits, and after one frame of 1 and a long
    /// silence the same values, where a band has rung down to a zero whose sign may differ, the bank's the
    /// negative one.
    template <std::size_t Sections, typename S, std::size_t Bands>
    std::size_t is_svf(const filter_bank_spec<S, Bands>& spec) {
        using bank = filter_bank<S, 1, Bands, Sections>;
        std::array<band_section<S>, Bands * Sections> rows{};
        const auto                                    filter = filter_of<S, Bands, Sections>(spec, rows);
        const std::vector<S>                          loud   = noise_of<S>(sized<std::size_t>(4096, 512), 5);
        const std::vector<S>                          out    = rig<bank>(filter).run(loud);
        std::vector<S>                                pulse(sized<std::size_t>(65536, 512), S(0));
        pulse[0]                      = S(1);
        const std::vector<S> rung     = rig<bank>(filter).run(pulse);
        std::size_t          differs  = 0;
        std::size_t          negative = 0;
        std::size_t          other    = 0;
        for (std::size_t b = 0; b < Bands; ++b) {
            const std::vector<S> want = through_svf(&filter.section(b, 0), Sections, loud);
            for (std::size_t f = 0; f < want.size(); ++f) {
                differs += differing(want[f], out[f * Bands + b]);
            }
            const std::vector<S> quiet = through_svf(&filter.section(b, 0), Sections, pulse);
            for (std::size_t f = 0; f < quiet.size(); ++f) {
                const S mine = rung[f * Bands + b];
                if (differing(quiet[f], mine) != 0) {
                    // Two zeros of unlike signs are one value, read by their bits.
                    const bool both_zero = std::fpclassify(quiet[f]) == FP_ZERO && std::fpclassify(mine) == FP_ZERO;
                    (both_zero && std::signbit(mine) ? negative : other) += 1;
                }
            }
        }
        EXPECT_EQ(differs, 0U) << Bands << " bands of " << Sections;
        EXPECT_EQ(other, 0U) << Bands << " bands of " << Sections;
        std::printf("[ filter bank ] svf: %s, %lu bands of %lu: %lu of %lu values of a ring down differ, each a zero "
                    "the bank writes negative\n",
                    name_of<S>(), count(Bands), count(Sections), count(negative), count(rung.size()));
        return negative;
    }

    // @relation(CAT-FILTER-BANK-004, CAT-FILTER-BANK-034, scope=function)
    TYPED_TEST(filter_bank_stage, ABandIsSvfOfTheSameWords) {
        using sample         = TypeParam;
        std::size_t negative = is_svf<1>(vocoder<sample>());
        negative += is_svf<2>(octaves<sample>());
        if constexpr (!emulated) {
            negative += is_svf<3>(third_octaves<sample>());
            negative += is_svf<4>(third_octaves<sample>());
            EXPECT_GT(negative, 0U) << "a silence long enough for a band to reach a zero";
        }
        else {
            static_cast<void>(negative);
        }
    }

    /// `section_by_hand()` as a compiler that may fuse compiles it: the last product of each sum is added
    /// unrounded.
    template <typename S>
    S section_fused(const band_section<S>& w, std::array<S, 2>& ic, S x) {
        const S v3 = x - ic[1];
        const S v1 = std::fma(w.a1, ic[0], w.a2 * v3);
        const S v2 = std::fma(w.g, v1, ic[1]);
        ic[0]      = S(2) * v1 - ic[0];
        ic[1]      = S(2) * v2 - ic[1];
        return w.m1 * v1;
    }

    /// Whether `std::fma` leaves its product unrounded: newlib's in double, where no instruction does it, is a
    /// multiply and an add.
    template <typename S>
    bool fma_fuses() {
        volatile S over = S(1) + std::numeric_limits<S>::epsilon(); // read at run time: a constant is folded exactly
        const S    x    = over;
        return std::fma(x, x, -(x * x)) > S(0);
    }

    // The bank against the same sections with their sums fused, under noise: other bits, a rounding apart.
    // Where the target's `fma` does not fuse they are the same.
    //
    // @relation(CAT-FILTER-BANK-034, scope=function)
    TYPED_TEST(filter_bank_stage, FusedSumsAreARoundingApart) {
        using sample                                                = TypeParam;
        constexpr std::size_t                              bands    = 31;
        constexpr std::size_t                              sections = 2;
        const std::size_t                                  frames   = sized<std::size_t>(4096, 256);
        std::array<band_section<sample>, bands * sections> rows{};
        const auto                filter = filter_of<sample, bands, sections>(third_octaves<sample>(), rows);
        const std::vector<sample> in     = noise_of<sample>(frames, 5);
        const std::vector<sample> out    = rig<filter_bank<sample, 1, bands, sections>>(filter).run(in);
        std::size_t               differ = 0;
        double                    worst  = 0.0;
        for (std::size_t b = 0; b < bands; ++b) {
            std::array<std::array<sample, 2>, sections> ic{};
            for (std::size_t f = 0; f < frames; ++f) {
                sample v = in[f];
                for (std::size_t s = 0; s < sections; ++s) {
                    v = section_fused(filter.section(b, s), ic[s], v);
                }
                const sample mine = out[f * bands + b];
                differ += differing(v, mine);
                worst = std::max(worst, std::fabs(static_cast<double>(v) - static_cast<double>(mine)));
            }
        }
        std::printf("[ filter bank ] fused: %s, 31 bands of 2 under noise within 0.5: %lu of %lu values differ, by "
                    "%.3g at most\n",
                    name_of<sample>(), count(differ), count(out.size()), worst);
        if (fma_fuses<sample>()) {
            EXPECT_GT(differ, out.size() / 4);
        }
        else {
            EXPECT_TRUE(emulated) << "a hosted target's fma fuses";
            EXPECT_EQ(differ, 0U);
        }
        EXPECT_LT(worst, 4.0 * static_cast<double>(std::numeric_limits<sample>::epsilon()));
    }

    // @relation(CAT-FILTER-BANK-004, scope=function)
    TYPED_TEST(filter_bank_stage, EachChannelIsABankOfItsOwn) {
        using sample = TypeParam;
        std::array<band_section<sample>, 20> rows{};
        const auto                           filter = filter_of<sample, 10, 2>(octaves<sample>(), rows);
        const auto other = filter_of<sample, 10, 2>(octaves<sample>().with_fit(band_fit::centre),
                                                    rows); // held by value, so `filter` is its own
        const auto alone = [&](auto form) {
            constexpr redesign                      how = form.value;
            const std::vector<sample>               all = noise_of<sample>(3 * 400, 17);
            rig<filter_bank<sample, 3, 10, 2, how>> three(filter);
            std::vector<sample>                     first(all.begin(), all.begin() + 3 * 100);
            std::vector<sample>                     rest(all.begin() + 3 * 100, all.end());
            std::vector<sample>                     out = three.run(first);
            three.set(other, 200);
            const std::vector<sample> more = three.run(rest);
            out.insert(out.end(), more.begin(), more.end());
            for (std::size_t c = 0; c < 3; ++c) {
                std::vector<sample> one(400);
                for (std::size_t f = 0; f < 400; ++f) {
                    one[f] = all[3 * f + c];
                }
                rig<filter_bank<sample, 1, 10, 2, how>> mono(filter);
                std::vector<sample> got = mono.run(std::vector<sample>(one.begin(), one.begin() + 100));
                mono.set(other, 200);
                const std::vector<sample> tail = mono.run(std::vector<sample>(one.begin() + 100, one.end()));
                got.insert(got.end(), tail.begin(), tail.end());
                std::size_t wrong = 0;
                for (std::size_t f = 0; f < 400; ++f) {
                    for (std::size_t b = 0; b < 10; ++b) {
                        wrong += differing(got[f * 10 + b], out[f * 30 + b * 3 + c]);
                    }
                }
                EXPECT_EQ(wrong, 0U) << c;
            }
        };
        alone(std::integral_constant<redesign, redesign::steps>{});
        alone(std::integral_constant<redesign, redesign::ramps>{});
    }


    // --- The response ----------------------------------------------------------------------------

    /// What a bank's bands measure against the closed form, in dB.
    struct measured {
        double closed = 0.0;     ///< the worst at a centre, an edge or a neighbour's centre
        double loud   = -1000.0; ///< the most a band passes of the next centre up, short of the top one
    };

    /// Every band of `spec` from the stage's impulse response, at its centre, its edges and its neighbours'
    /// centres, against the Butterworth band-pass of the spec's own numbers.
    template <std::size_t Sections, typename S, std::size_t Bands>
    measured against_the_closed_form(const filter_bank_spec<S, Bands>& spec, std::size_t each = 1) {
        using bank = filter_bank<S, 1, Bands, Sections>;
        std::array<band_section<S>, Bands * Sections> rows{};
        const auto                                    filter = filter_of<S, Bands, Sections>(spec, rows);
        const std::size_t    frames = filter.practical_tail_frames() * (std::is_same<S, double>::value ? 2 : 1) + 64;
        const std::vector<S> out    = impulse_of(bank(filter), frames);
        measured             worst{};
        for (std::size_t b = 0; b < Bands; b += each) {
            const band_form form = form_of(spec.bands.centre[b], spec.bands.q[b], spec.fit);
            const auto      see  = [&](long double f) -> double {
                const double got = decibels(filter_bank_support::transform_at(out, Bands, b, f).gain());
                worst.closed     = std::max(worst.closed, std::fabs(got - decibels(form.gain(Sections, f))));
                return got;
            };
            see(static_cast<long double>(spec.bands.centre[b]));
            if (spec.fit == band_fit::edges) {
                for (const long double edge : edges_of(spec.bands.centre[b], spec.bands.q[b])) {
                    see(edge);
                }
            }
            if (b > 0) {
                see(static_cast<long double>(spec.bands.centre[b - 1]));
            }
            if (b + 1 < Bands) {
                const double next = see(static_cast<long double>(spec.bands.centre[b + 1]));
                worst.loud        = std::max(worst.loud, next);
            }
        }
        return worst;
    }

    // At the stage's output, so that its rounding is in it: a third-octave list at two rates, an octave list
    // and 24 bands of a Q of 20.
    //
    // @relation(CAT-FILTER-BANK-006, scope=function)
    TYPED_TEST(filter_bank_stage, ABandIsTheButterworthBandPass) {
        using sample          = TypeParam;
        constexpr double most = std::is_same<sample, float>::value ? 0.05 : 1e-7;
        const auto       line = [&](const char* what, std::size_t sections, const measured& got) {
            std::printf(
                "[ filter bank ] response: %s, %s, %lu section(s): within %.2e dB of the closed form; %.2f dB at "
                      "most at the next centre up\n",
                name_of<sample>(), what, count(sections), got.closed, got.loud);
            EXPECT_LT(got.closed, most) << what << ", " << sections;
        };
        if constexpr (emulated) {
            if constexpr (std::is_same<sample, float>::value) {
                line("ten octave bands, each third", 1, against_the_closed_form<1>(octaves<sample>(), 3));
            }
            else {
                // A board in software double would run for minutes: the words are held to the closed form in
                // test_filter_bank_design.cpp and the frames to those words above, on a board too.
                const auto top = one_band<sample>(4000.0, 1.4, band_fit::edges);
                line("one octave band", 2, against_the_closed_form<2>(top));
            }
        }
        else {
            // Every band in float; in double, whose tails are as long and whose transform is slower than all
            // the rest of the battery, each third band.
            constexpr std::size_t each  = std::is_same<sample, float>::value ? 1 : 3;
            const measured        one   = against_the_closed_form<1>(third_octaves<sample>());
            const measured        two   = against_the_closed_form<2>(third_octaves<sample>(), each);
            const measured        three = against_the_closed_form<3>(third_octaves<sample>(), each);
            line("31 third-octaves at 48 kHz", 1, one);
            line("31 third-octaves at 48 kHz", 2, two);
            line("31 third-octaves at 48 kHz", 3, three);
            EXPECT_NEAR(one.loud, -7.03, 0.01);
            EXPECT_NEAR(two.loud, -12.41, 0.01);
            EXPECT_NEAR(three.loud, -18.29, 0.01);
            line("31 third-octaves at 96 kHz", 1, against_the_closed_form<1>(third_octaves<sample>(96000.0), each));
            line("ten octaves", 1, against_the_closed_form<1>(octaves<sample>()));
            line("ten octaves", 4, against_the_closed_form<4>(octaves<sample>(), each));
            line("24 bands of Q 20", 2, against_the_closed_form<2>(vocoder<sample>(), each));
        }
    }


    // --- The pins --------------------------------------------------------------------------------

    /// The bits of a run: FNV-1a-64 over its sample words, one word a step (a pin).
    template <typename S>
    std::uint64_t fingerprint(const std::vector<S>& values) {
        std::uint64_t h = 0xCBF29CE484222325ull;
        for (const S v : values) {
            h ^= bits_of(v);
            h *= 0x100000001B3ull;
        }
        return h;
    }

    /// The pinned designs' words, by arithmetic alone, so that no maths library is in a pin. No corner is
    /// so low that a value of the runs is subnormal.
    template <typename S, std::size_t Count>
    std::array<band_section<S>, Count> pinned_rows(bool second) {
        std::array<band_section<S>, Count> rows{};
        for (std::size_t i = 0; i < Count; ++i) {
            const double at      = static_cast<double>(i);
            const S      g       = static_cast<S>(second ? 0.05 + 0.0625 * at : 0.03 + 0.03125 * at);
            const S      k       = static_cast<S>(second ? 0.25 : 0.5 + 0.125 * static_cast<double>(i % 5));
            const auto   derived = catenae::detail::svf_derived(g, k);
            rows[i]              = {g, k, static_cast<S>(second ? 0.75 : 0.5), derived[0], derived[1]};
        }
        return rows;
    }

    /// One pinned run, 1,024 frames from reset: the first design for 300 and then the second, which the
    /// moving form ramps to over 400 and rests at for the last 324.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, redesign Form>
    std::uint64_t pinned() {
        using filter                                      = filter_bank_design<S, Bands, Sections>;
        const auto                                     a  = pinned_rows<S, Bands * Sections>(false);
        const auto                                     b  = pinned_rows<S, Bands * Sections>(true);
        const std::vector<S>                           in = noise_of<S>(1024 * Ch, 71);
        std::vector<S>                                 out(in.size() * Bands);
        rig<filter_bank<S, Ch, Bands, Sections, Form>> mine(filter::from_table(a, {}));
        mine.run(in.data(), 300, out.data());
        mine.set(filter::from_table(b, {}), 400);
        mine.run(in.data() + 300 * Ch, 724, out.data() + 300 * Ch * Bands);
        return fingerprint(out);
    }

    /// One shape in both forms and both formats, printed and held to its row.
    template <std::size_t Bands, std::size_t Sections, std::size_t Ch>
    void holds_its_pins() {
        namespace pins = catenae_test::filter_bank_fingerprints;
        const std::string name =
            std::to_string(Bands) + "_bands_" + std::to_string(Sections) + "_sections_" + std::to_string(Ch) + "_ch";
        const std::uint64_t steps_f32 = pinned<float, Ch, Bands, Sections, redesign::steps>();
        const std::uint64_t steps_f64 = pinned<double, Ch, Bands, Sections, redesign::steps>();
        const std::uint64_t ramps_f32 = pinned<float, Ch, Bands, Sections, redesign::ramps>();
        const std::uint64_t ramps_f64 = pinned<double, Ch, Bands, Sections, redesign::ramps>();
        std::printf("[ pin filter bank ] {\"%s\", 0x%016llxull, 0x%016llxull, 0x%016llxull, 0x%016llxull},\n",
                    name.c_str(), static_cast<unsigned long long>(steps_f32),
                    static_cast<unsigned long long>(steps_f64), static_cast<unsigned long long>(ramps_f32),
                    static_cast<unsigned long long>(ramps_f64));
        const pins::row* row = nullptr;
        for (const pins::row& r : pins::rows) {
            if (name == r.name) {
                row = &r;
            }
        }
        if (row == nullptr) {
            ADD_FAILURE() << name << " has no pin";
            return;
        }
        EXPECT_EQ(steps_f32, row->steps_f32) << name << ", steps in float";
        EXPECT_EQ(steps_f64, row->steps_f64) << name << ", steps in double";
        EXPECT_EQ(ramps_f32, row->ramps_f32) << name << ", ramps in float";
        EXPECT_EQ(ramps_f64, row->ramps_f64) << name << ", ramps in double";
    }

    // @relation(CAT-FILTER-BANK-007, scope=function)
    TEST(filter_bank_pins, ThePinsHold) {
        holds_its_pins<1, 1, 1>();
        holds_its_pins<10, 1, 2>();
        holds_its_pins<2, 4, 1>();
        holds_its_pins<31, 3, 1>();
        holds_its_pins<24, 2, 1>();
    }


    // --- Configured by its design ----------------------------------------------------------------

    // @relation(CAT-FILTER-BANK-020, scope=function)
    TYPED_TEST(filter_bank_shapes, ItIsConfiguredByItsDesign) {
        using sample = typename TypeParam::sample;
        using steps  = typename TypeParam::steps;
        using ramps  = typename TypeParam::ramps;
        static_assert(std::is_same<typename steps::design_type, typename TypeParam::filter>::value, "the filter");
        static_assert(std::is_same<typename ramps::design_type, typename TypeParam::ramped>::value, "and its length");
        const auto               good = spec_at<sample, TypeParam::bands>(place::list);
        const auto               next = spec_at<sample, TypeParam::bands>(place::sharp);
        typename TypeParam::rows one{};
        typename TypeParam::rows two{};
        const auto               stepped = asked_for<steps>(good, one);
        const auto               ramped  = asked_for<ramps>(good, one, std::uint32_t{480});
        ASSERT_TRUE(stepped.has_value() && ramped.has_value());
        const auto want = filter_bank_support::table_of<TypeParam::sections>(good).sections;
        EXPECT_EQ(differing(rows_of(stepped->design()), want), 0U);
        EXPECT_EQ(differing(rows_of(ramped->design().filter), want), 0U);
        EXPECT_EQ(ramped->design().ramp_frames, 480U);
        const auto other = filter_of<sample, TypeParam::bands, TypeParam::sections>(next, two);
        auto       a     = *stepped;
        auto       b     = *ramped;
        a.set_design(other);
        b.set_design(b.design().with_filter(other).with_ramp_frames(7));
        EXPECT_EQ(differing(rows_of(a.design()), rows_of(other)), 0U);
        EXPECT_EQ(differing(rows_of(b.design().filter), rows_of(other)), 0U);
        EXPECT_EQ(b.design().ramp_frames, 7U);
        // A spec the designer refuses is its status, and so is a length past 2^24 frames.
        auto bad       = good;
        bad.bands.q[0] = sample(0);
        const auto no  = asked_for<steps>(bad, one);
        const auto nor = asked_for<ramps>(bad, one, std::uint32_t{480});
        const auto far = asked_for<ramps>(good, one, (std::uint32_t{1} << 24U) + 1);
        ASSERT_FALSE(no.has_value() || nor.has_value() || far.has_value());
        EXPECT_EQ(static_cast<int>(no.error()), static_cast<int>(catenae::status::invalid_argument));
        EXPECT_EQ(static_cast<int>(nor.error()), static_cast<int>(catenae::status::invalid_argument));
        EXPECT_EQ(static_cast<int>(far.error()), static_cast<int>(catenae::status::out_of_range));
    }


    // --- Its numbers -----------------------------------------------------------------------------

    template <typename A, typename B>
    void reports_the_same(const A& stage, const B& filter) {
        EXPECT_EQ(bits_of(stage.latency().nominal), bits_of(filter.latency().nominal));
        EXPECT_EQ(bits_of(stage.latency().deviation), bits_of(filter.latency().deviation));
        EXPECT_EQ(stage.tail_frames(), filter.tail_frames());
        EXPECT_EQ(stage.practical_tail_frames(), filter.practical_tail_frames());
        EXPECT_EQ(catenae::detail::residue_bits(stage.flush_residue()),
                  catenae::detail::residue_bits(filter.flush_residue()));
    }

    /// The frames a chain that holds one bank flushes at `which`, and what it writes last.
    template <typename Stage>
    std::size_t flushed(const Stage& stage, catenae::tail which) {
        using sample    = typename filter_bank_support::shape_of<Stage>::sample;
        const auto path = catenae::chain(stage);
        using path_t    = std::remove_const_t<decltype(path)>;
        catenae::memory_of<path_t> memory{};
        path.reset(memory);
        const std::vector<sample> in = noise_of<sample>(64 * Stage::input_port::channels, 9);
        std::vector<sample>       out(64 * Stage::output_port::channels);
        EXPECT_EQ(path.process(memory, catenae::span<const sample>(in), catenae::span<sample>(out)), 64U);
        std::size_t frames = 0;
        for (std::size_t got = 1; got > 0;) {
            got = path.flush(memory, catenae::span<sample>(out), which);
            frames += got;
        }
        return frames;
    }

    // Its numbers are its design's in either form and at any length, and a chain flushes that many frames.
    //
    // @relation(CAT-FILTER-BANK-021, scope=function)
    TYPED_TEST(filter_bank_stage, ItsNumbersAreItsDesignsAndAChainsFlush) {
        using sample = TypeParam;
        using form   = shape<sample, 1, 4, 2>;
        typename form::rows rows{};
        const auto          filter = filter_of<sample, 4, 2>(
            {{{sample(0.02), sample(0.05), sample(0.1), sample(0.2)}, {sample(2), sample(2), sample(2), sample(2)}},
                      band_fit::edges},
            rows);
        reports_the_same(typename form::steps(filter), filter);
        for (const std::uint32_t length : {std::uint32_t{0}, std::uint32_t{4800}, std::uint32_t{1} << 24U}) {
            reports_the_same(typename form::ramps(filter, length), filter);
        }
        for (const catenae::tail which : {catenae::tail::practical, catenae::tail::exact}) {
            const std::size_t want =
                which == catenae::tail::exact ? filter.tail_frames() : filter.practical_tail_frames();
            EXPECT_EQ(flushed(typename form::steps(filter), which), want);
            EXPECT_EQ(flushed(typename form::ramps(filter, 4800), which), want);
        }
    }


    // --- Silence ---------------------------------------------------------------------------------

    /// Noise and then silence for the design's exact tail: what is written after it is at most the residue.
    template <typename Stage, std::size_t Bands, std::size_t Sections, typename S>
    void comes_to_rest(const filter_bank_spec<S, Bands>& spec) {
        std::array<band_section<S>, Bands * Sections> rows{};
        rig<Stage>                                    mine(filter_of<S, Bands, Sections>(spec, rows));
        static_cast<void>(mine.run(noise_of<S>(4000 * rig<Stage>::ch, 13, 1.0)));
        const double before = mine.hold(S(0), mine.stage.practical_tail_frames());
        const double during = mine.hold(S(0), 256);
        mine.hold(S(0), mine.stage.tail_frames());
        const double after   = mine.hold(S(0), 4096);
        const double residue = filter_bank_support::residue_of(mine.stage.flush_residue());
        std::printf("[ filter bank ] silence: %s, %lu bands of %lu: %.3g past the practical tail, %.3g past the exact "
                    "one, whose residue is %.3g\n",
                    name_of<S>(), count(Bands), count(Sections), during, after, residue);
        EXPECT_GT(before, 0.0);
        EXPECT_LT(during, 1e-6 * before + 1e-12) << "120 dB down";
        EXPECT_LE(after, residue);
    }

    // @relation(CAT-FILTER-BANK-025, CAT-FILTER-BANK-DESIGN-021, scope=function)
    TYPED_TEST(filter_bank_stage, SilenceBringsItToRest) {
        using sample = TypeParam;
        if constexpr (emulated) {
            const auto top = one_band<sample>(8000.0, 1.4, band_fit::edges);
            comes_to_rest<filter_bank<sample, 1, 1, 2>, 1, 2>(top);
        }
        else {
            comes_to_rest<filter_bank<sample, 1, 10, 1>, 10, 1>(octaves<sample>());
            comes_to_rest<filter_bank<sample, 1, 10, 3, redesign::ramps>, 10, 3>(octaves<sample>());
            if constexpr (std::is_same<sample, float>::value) {
                comes_to_rest<filter_bank<sample, 1, 31, 2>, 31, 2>(third_octaves<sample>());
            }
        }
    }


    // --- In a chain ------------------------------------------------------------------------------

    // Found by its type and by a name and given a design there, in either form, between a stage of its input's
    // width and one of its output's.
    //
    // @relation(CAT-FILTER-BANK-022, scope=function)
    TYPED_TEST(filter_bank_stage, AChainFindsItAndGivesItADesign) {
        using sample    = TypeParam;
        const auto over = [](auto form) {
            using bank = filter_bank<sample, 2, 10, 1, form.value>;
            std::array<band_section<sample>, 10> rows{};
            const auto first  = design_for<bank>(filter_of<sample, 10, 1>(octaves<sample>(), rows), 0);
            const auto second = design_for<bank>(filter_of<sample, 10, 1>(filter_bank_spec<sample, 10>{}, rows), 0);
            const std::vector<sample> in   = noise_of<sample>(2 * 500, 37);
            const auto                from = [&in](const auto& path) -> std::vector<sample> {
                catenae::memory_of<std::decay_t<decltype(path)>> memory{};
                path.reset(memory);
                std::vector<sample> out(500 * 20);
                EXPECT_EQ(path.process(memory, catenae::span<const sample>(in), catenae::span<sample>(out)), 500U);
                return out;
            };
            const catenae::gain<sample, 2>  half(sample(0.5), 0);
            const catenae::gain<sample, 20> twice(sample(2), 0);
            const auto                      want    = from(half | bank(second) | twice);
            auto                            by_type = half | bank(first) | twice;
            auto                            by_name = half | catenae::name<analyzer_name>(bank(first)) | twice;
            EXPECT_GT(differing(from(by_type), want), 0U) << "another design's output";
            catenae::apply_design<bank>(by_type, second);
            catenae::apply_design<analyzer_name>(by_name, second);
            EXPECT_EQ(differing(from(by_type), want), 0U) << "by its type";
            EXPECT_EQ(differing(from(by_name), want), 0U) << "by its name";
        };
        over(std::integral_constant<redesign, redesign::steps>{});
        over(std::integral_constant<redesign, redesign::ramps>{});
    }

    // A bank says how many bands it writes, so a multiband stands on one: each band through a gain of its
    // own and added, against the bank's output weighed and added by hand.
    //
    // @relation(CAT-FILTER-BANK-022, CAT-SPLITS-INTO-BANDS-002, scope=function)
    TYPED_TEST(filter_bank_stage, AMultibandStandsOnIt) {
        using sample = TypeParam;
        using bank   = filter_bank<sample, 2, 3, 2, redesign::ramps>;
        using level  = catenae::gain<sample, 2>;
        static_assert(catenae::splits_into_bands<filter_bank<sample, 2, 3>>::value == 3
                          && catenae::splits_into_bands<bank>::value == 3
                          && catenae::splits_into_bands<filter_bank<sample, 1, 31, 3>>::value == 31,
                      "its count of bands, in either form");
        std::array<band_section<sample>, 6> rows{};
        const bank                          split(filter_of<sample, 3, 2>(filter_bank_spec<sample, 3>{}, rows), 64);
        const auto path = catenae::multiband_of(split, level(sample(0.5), 0), level(sample(2), 0), level(sample(1), 0));
        using path_t    = std::remove_const_t<decltype(path)>;
        catenae::memory_of<path_t> memory{};
        path.reset(memory);
        const std::vector<sample> in = noise_of<sample>(2 * 300, 43);
        std::vector<sample>       out(in.size());
        EXPECT_EQ(path.process(memory, catenae::span<const sample>(in), catenae::span<sample>(out)), 300U);
        const std::vector<sample> bands = rig<bank>(split).run(in);
        std::size_t               wrong = 0;
        for (std::size_t f = 0; f < 300; ++f) {
            for (std::size_t c = 0; c < 2; ++c) {
                const sample sum =
                    bands[f * 6 + c] * sample(0.5) + bands[f * 6 + 2 + c] * sample(2) + bands[f * 6 + 4 + c];
                wrong += differing(sum, out[2 * f + c]);
            }
        }
        EXPECT_EQ(wrong, 0U);
    }


    // --- What is not finite ----------------------------------------------------------------------

    template <typename S, redesign Form>
    void stays_until_a_reset(S bad) {
        std::array<band_section<S>, 20> rows{};
        const auto                      first  = filter_of<S, 10, 2>(octaves<S>(), rows);
        const auto                      second = filter_of<S, 10, 2>(octaves<S>().with_fit(band_fit::centre), rows);
        std::vector<S>                  in(2 * 300, S(0.25));
        in[2 * 100] = bad;
        rig<filter_bank<S, 2, 10, 2, Form>> mine(first);
        const auto                          finite = [](const std::vector<S>& out, std::size_t c) -> std::size_t {
            std::size_t n = 0;
            for (std::size_t i = c; i < out.size(); i += 2) {
                n += std::isfinite(out[i]) ? std::size_t{1} : std::size_t{0};
            }
            return n;
        };
        const std::vector<S> out = mine.run(in);
        EXPECT_EQ(finite(out, 0), 100U * 10U) << "every band, from that frame on";
        EXPECT_EQ(finite(out, 1), 300U * 10U) << "and the other channel never";
        const std::vector<S> calm(2 * 300, S(0.25));
        for (const std::uint32_t length : {std::uint32_t{0}, std::uint32_t{64}}) {
            mine.set(length == 0 ? second : first, length);
            const std::vector<S> after = mine.run(calm);
            EXPECT_EQ(finite(after, 0), 0U) << "a new design does not clear it";
            EXPECT_EQ(finite(after, 1), 300U * 10U);
        }
        mine.reset();
        const std::vector<S> cleared = mine.run(calm);
        EXPECT_EQ(finite(cleared, 0) + finite(cleared, 1), 2U * 300U * 10U) << "a reset does";
    }

    // @relation(CAT-FILTER-BANK-035, scope=function)
    TYPED_TEST(filter_bank_stage, AValueThatIsNotFiniteStaysUntilAReset) {
        using sample = TypeParam;
        for (const sample bad : {std::numeric_limits<sample>::quiet_NaN(), std::numeric_limits<sample>::infinity()}) {
            stays_until_a_reset<sample, redesign::steps>(bad);
            stays_until_a_reset<sample, redesign::ramps>(bad);
        }
    }


    // --- The audit level -------------------------------------------------------------------------

    /// The two checks of one form, whose design is new, so that a ramp would start in the call: at audit a
    /// call that fails one reaches the handler with nothing written and no state moved.
    template <typename S, redesign Form>
    void checks_a_call() {
        using stage = filter_bank<S, 2, 3, 1, Form>;
        std::array<band_section<S>, 3> rows{};
        rig<stage>                     mine(filter_of<S, 3, 1>(filter_bank_spec<S, 3>{}, rows));
        mine.set(filter_of<S, 3, 1>(spec_at<S, 3>(place::sharp), rows), 100);
        const std::vector<S>        in(8 * 2, S(0.5));
        [[maybe_unused]] const auto is_refused = [&](std::size_t values, catenae::check expected) {
            std::vector<S>              out(8 * 2 * 3, S(7));
            const typename stage::state before = mine.st;
            catenae::no_workspace       ws{};
            CATENAE_EXPECT_CHECK(expected, static_cast<void>(mine.stage.run(mine.st, ws, catenae::span<const S>(in),
                                                                            catenae::span<S>(out.data(), values))));
            EXPECT_EQ(differing(out, std::vector<S>(out.size(), S(7))), 0U) << "a value was written";
            EXPECT_EQ(std::memcmp(&mine.st, &before, sizeof(before)), 0) << "the state moved";
        };
        if constexpr (catenae::detail::k_audit_level) {
            is_refused(8 * 2 * 3 - 1, catenae::check::index_out_of_range);
            is_refused(0, catenae::check::index_out_of_range);
        }
        if constexpr (catenae::detail::k_subnormal_control<S>) {
            const catenae_test::flush_to_zero_scope other(CATENAE_FLUSH_TO_ZERO == 0);
            if constexpr (catenae::detail::k_audit_level) {
                is_refused(8 * 2 * 3, catenae::check::flush_to_zero);
            }
            else {
                static_cast<void>(mine.run(in)); // at the boundary level nothing is read
            }
        }
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(mine.run(in))); // the battery's setting is the build's
    }

    // @relation(CAT-FILTER-BANK-026, scope=function)
    TYPED_TEST(filter_bank_stage, WhatACallChecksAtTheAuditLevel) {
        checks_a_call<TypeParam, redesign::steps>();
        checks_a_call<TypeParam, redesign::ramps>();
    }

} // namespace
