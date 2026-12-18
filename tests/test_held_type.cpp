/// @file test_held_type.cpp
/// @brief An `emit`, an `overlay` and a `tap` found by the type of what they hold, and their held
/// thing's design (include/catenae/chain.h, emit.h, overlay.h, tap.h).
//
// Copyright 2026 Timothy Place

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/delay.h"
#include "catenae/emit.h"
#include "catenae/gain.h"
#include "catenae/loudness_meter.h"
#include "catenae/named.h"
#include "catenae/noise.h"
#include "catenae/overlay.h"
#include "catenae/peak_meter.h"
#include "catenae/ppm_meter.h"
#include "catenae/tap.h"
#include "catenae/tone.h"
#include "catenae/unit.h"
#include "catenae_fixtures/controlled.h"

namespace held_type_test {

    /// A generator made from an int or a double, neither explicit, whose design is an int: a
    /// conversion to its design is a better match than one to the generator.
    struct converted {
        using output_port = catenae::port<float, 1>;
        using design_type = int;

        struct state {};

        static constexpr bool rests_at_zero = true;

        constexpr converted(int) noexcept
        : how(1) {}

        constexpr converted(double) noexcept
        : how(2) {}

        constexpr int design() const noexcept {
            return 0;
        }

        constexpr void set_design(const int&) noexcept {}

        void generate(state&, catenae::span<float>) const noexcept {}

        int how; ///< which constructor made it
    };


    /// A generator with a design it returns and none it takes.
    struct read_only {
        using output_port = catenae::port<float, 1>;
        using design_type = int;

        struct state {};

        static constexpr bool rests_at_zero = true;

        explicit constexpr read_only(const int&) noexcept {}

        constexpr int design() const noexcept {
            return 0;
        }

        void generate(state&, catenae::span<float>) const noexcept {}
    };


    /// A generator whose `design()` returns another type than its `design_type`.
    struct another_type {
        using output_port = catenae::port<float, 1>;
        using design_type = int;

        struct state {};

        static constexpr bool rests_at_zero = true;

        explicit constexpr another_type(const int&) noexcept {}

        constexpr float design() const noexcept {
            return 0.0f;
        }

        constexpr void set_design(const int&) noexcept {}

        void generate(state&, catenae::span<float>) const noexcept {}
    };


    /// A generator whose `set_design()` can fail.
    struct can_fail {
        using output_port = catenae::port<float, 1>;
        using design_type = int;

        struct state {};

        static constexpr bool rests_at_zero = true;

        explicit constexpr can_fail(const int&) noexcept {}

        constexpr int design() const noexcept {
            return 0;
        }

        constexpr void set_design(const int&) {}

        void generate(state&, catenae::span<float>) const noexcept {}
    };

} // namespace held_type_test


namespace catenae {

    template <>
    struct is_generator<held_type_test::converted> : std::true_type {};

    template <>
    struct is_generator<held_type_test::read_only> : std::true_type {};

    template <>
    struct is_generator<held_type_test::another_type> : std::true_type {};

    template <>
    struct is_generator<held_type_test::can_fail> : std::true_type {};

} // namespace catenae


namespace {

    namespace unit = catenae::unit;
    using catenae_fixtures::counter;
    using catenae_fixtures::leveled;
    using catenae_fixtures::sloped;
    using catenae_fixtures::swept;

    using level_port = catenae::control_port<float, unit::level>;
    using leveled_t  = leveled<2>;
    using sloped_t   = sloped<2>;
    using counter_t  = counter<2>;
    using swept_t    = swept<2>;
    using tone_t     = catenae::tone<float, 2>;
    using noise_t    = catenae::noise<float, 2>;
    using meter_t    = catenae::peak_meter<float, 2, 48>;
    using ppm_t      = catenae::ppm_meter<float, 2, 48>;
    using loudness_t = catenae::loudness_meter<float, 2, 480, 10>;
    using delay3_t   = catenae::delay<float, 2, 3>;
    using delay7_t   = catenae::delay<float, 2, 7>;

    struct first;
    struct second;

    /// Whether T names a `design_type`.
    template <typename T, typename = void>
    struct names_a_design : std::false_type {};

    template <typename T>
    struct names_a_design<T, std::void_t<typename T::design_type>> : std::true_type {};

    /// Whether T has a `design()`.
    template <typename T, typename = void>
    struct returns_a_design : std::false_type {};

    template <typename T>
    struct returns_a_design<T, std::void_t<decltype(std::declval<const T&>().design())>> : std::true_type {};

    /// Whether T has a `set_design()` that takes a D.
    template <typename T, typename D, typename = void>
    struct takes_a_design : std::false_type {};

    template <typename T, typename D>
    struct takes_a_design<T, D, std::void_t<decltype(std::declval<T&>().set_design(std::declval<const D&>()))>>
    : std::true_type {};

    /// Whether a holder has none of the four parts of a design's surface, for a design D.
    template <typename Holder, typename D>
    constexpr bool has_no_design =
        !names_a_design<Holder>::value && !returns_a_design<Holder>::value && !takes_a_design<Holder, D>::value
        && !std::is_constructible<Holder, const D&>::value;

    /// Whether a holder is the size of what it holds, trivially copyable and of standard layout.
    template <typename Holder, typename Held>
    constexpr bool is_as_its_held = sizeof(Holder) == sizeof(Held) && std::is_trivially_copyable<Holder>::value
                                    && std::is_standard_layout<Holder>::value;

    /// A level that moves every frame, inside the fixtures' clamp.
    std::vector<float> moving(std::size_t frames, float from) {
        std::vector<float> v(frames);
        for (std::size_t i = 0; i < frames; ++i) {
            v[i] = from + 0.125f * static_cast<float>(i % 9);
        }
        return v;
    }

    /// A chain run from rest over `frames` stereo frames of `in`, in place, with its controls.
    template <typename Chain, typename... Controls>
    std::vector<float> render(const Chain& chain, std::size_t frames, float in, const Controls&... controls) {
        catenae::memory_of<Chain> memory{};
        chain.reset(memory.state);
        std::vector<float> sound(frames * 2, in);
        const std::size_t  written = chain.process(memory, sound, sound, controls...);
        sound.resize(written * 2);
        return sound;
    }

    /// What a `leveled` generator writes under a level: frame n is g[n] n on both channels.
    std::vector<float> leveled_frames(const std::vector<float>& level) {
        std::vector<float> sound(level.size() * 2);
        for (std::size_t n = 0; n < level.size(); ++n) {
            sound[2 * n]     = level[n] * static_cast<float>(n);
            sound[2 * n + 1] = sound[2 * n];
        }
        return sound;
    }


    // @relation(CAT-EMIT-005, CAT-CONTROL-003, CAT-CHAIN-016, scope=function)
    TEST(held_type, AnEmitIsFoundByItsGeneratorsType) {
        using emit_t         = catenae::emit<2, leveled_t>;
        constexpr auto bare  = catenae::chain(catenae::emit{leveled_t{}});
        constexpr auto named = catenae::chain(catenae::name<first>(catenae::emit{leveled_t{}}));

        // The member, and its part of a state.
        static_assert(std::is_same<decltype(bare.stage<leveled_t>()), const emit_t&>::value, "the emit");
        static_assert(std::is_same<decltype(catenae::stage<leveled_t>(bare)), const emit_t&>::value, "the emit");
        static_assert(std::is_same<decltype(bare.stage<leveled_t>().generator()), const leveled_t&>::value, "its G");
        catenae::memory_of<decltype(bare)> memory{};
        static_assert(std::is_same<decltype(bare.stage_state<leveled_t>(memory.state)), leveled_t::state&>::value,
                      "the generator's state");
        EXPECT_EQ(&bare.stage<leveled_t>(), &bare.stage<emit_t>());
        EXPECT_EQ(&bare.stage<leveled_t>(), &bare.stage<0>());
        EXPECT_EQ(&bare.stage_state<leveled_t>(memory.state), &bare.stage_state<0>(memory.state));

        // The published entry is the emit's, as it was: no chain's type moves.
        static_assert(std::is_same<catenae::stage_traits<decltype(bare)>::controls,
                                   catenae::control_list<catenae::control_at<emit_t, level_port>>>::value,
                      "the entry keeps the emit's type");

        // The control, by the generator's type, by the emit's own and by a name: one sound.
        const std::vector<float> level        = moving(64, 0.5f);
        const auto               by_generator = render(bare, 64, 9.0f, catenae::control<leveled_t, unit::level>(level));
        const auto               by_emit      = render(bare, 64, 9.0f, catenae::control<emit_t, unit::level>(level));
        const auto               by_name      = render(named, 64, 9.0f, catenae::control<first, unit::level>(level));
        EXPECT_EQ(by_generator, leveled_frames(level));
        EXPECT_EQ(by_generator, by_emit);
        EXPECT_EQ(by_generator, by_name);

        // A generator of two controls, each by its unit; and two generator types, each by its own.
        constexpr auto           two = catenae::emit{leveled_t{}} | catenae::overlay{sloped_t{}};
        const std::vector<float> slope(64, 2.0f);
        const std::vector<float> offset(64, 0.25f);
        const auto               sum =
            render(two, 64, 0.0f, catenae::control<leveled_t, unit::level>(level),
                   catenae::control<sloped_t, unit::level>(slope), catenae::control<sloped_t, unit::phase>(offset));
        ASSERT_EQ(sum.size(), 128u);
        for (std::size_t n = 0; n < 64; ++n) {
            EXPECT_EQ(sum[2 * n], level[n] * static_cast<float>(n) + (2.0f * static_cast<float>(n) + 0.25f)) << n;
        }
    }


    // @relation(CAT-OVERLAY-005, CAT-CONTROL-003, CAT-CHAIN-023, scope=function)
    TEST(held_type, AnOverlayIsFoundByItsGeneratorsType) {
        using overlay_t      = catenae::overlay<2, leveled_t>;
        constexpr auto under = delay7_t{} | catenae::with_chunk<4>(catenae::chain(catenae::overlay{leveled_t{}}));
        constexpr auto bare  = catenae::chain(catenae::overlay{leveled_t{}});

        static_assert(std::is_same<decltype(bare.stage<leveled_t>()), const overlay_t&>::value, "the overlay");
        static_assert(std::is_same<catenae::stage_traits<decltype(bare)>::controls,
                                   catenae::control_list<catenae::control_at<overlay_t, level_port>>>::value,
                      "the entry keeps the overlay's type");
        EXPECT_EQ(&bare.stage<leveled_t>(), &bare.stage<0>());

        // Over silence, through a chain of its own chunk behind a delay: the generator's frames.
        const std::vector<float> level = moving(61, 1.0f);
        const auto by_generator        = render(under, 61, 0.0f, catenae::control<leveled_t, unit::level>(level));
        const auto by_overlay          = render(under, 61, 0.0f, catenae::control<overlay_t, unit::level>(level));
        EXPECT_EQ(by_generator, leveled_frames(level));
        EXPECT_EQ(by_generator, by_overlay);

        // The latency ahead of it, through the holders that carry its control.
        EXPECT_EQ(under.latency_before<leveled_t>().nominal, 7.0f);
        EXPECT_EQ(under.latency_before<overlay_t>().nominal, 7.0f);
        constexpr auto deeper =
            delay7_t{} | catenae::name<first>(delay3_t{} | catenae::with_chunk<4>(catenae::chain(overlay_t{})));
        EXPECT_EQ(deeper.latency_before<leveled_t>().nominal, 10.0f);
    }


    // @relation(CAT-TAP-005, CAT-CHAIN-016, CAT-CHAIN-023, scope=function)
    TEST(held_type, ATapIsFoundByItsAnalyzersType) {
        using tap_t         = catenae::tap<2, meter_t>;
        constexpr auto seen = delay7_t{} | catenae::tap{meter_t{}} | catenae::gain<float, 2>{0.5f, 0};

        static_assert(std::is_same<decltype(seen.stage<meter_t>()), const tap_t&>::value, "the tap");
        static_assert(std::is_same<decltype(seen.stage<meter_t>().analyzer()), const meter_t&>::value, "its A");
        catenae::memory_of<decltype(seen)> memory{};
        EXPECT_EQ(&seen.stage<meter_t>(), &seen.stage<1>());
        EXPECT_EQ(&seen.stage<meter_t>(), &seen.stage<tap_t>());
        EXPECT_EQ(&seen.stage_state<meter_t>(memory.state), &seen.stage_state<1>(memory.state));
        EXPECT_EQ(seen.latency_before<meter_t>().nominal, 7.0f);
        EXPECT_EQ(seen.latency_before<tap_t>().nominal, 7.0f);

        // A generator with no control, in an emit: found among the chain's members as a tap is.
        constexpr auto counted = delay3_t{} | catenae::emit{counter_t{}};
        EXPECT_EQ(&counted.stage<counter_t>(), &counted.stage<1>());
        EXPECT_EQ(counted.latency_before<counter_t>().nominal, 3.0f);
    }


    // @relation(CAT-NAMED-002, CAT-NAMED-004, CAT-EMIT-005, CAT-OVERLAY-005, scope=function)
    TEST(held_type, ANameHidesWhatItsStageHolds) {
        // Two holders of one controlled generator type, one named: the type finds the other.
        constexpr auto pair = catenae::emit{leveled_t{}} | catenae::gain<float, 2>{0.5f, 0}
                              | catenae::name<second>(catenae::overlay{leveled_t{}});
        static_assert(std::is_same<decltype(pair.stage<leveled_t>()), const catenae::emit<2, leveled_t>&>::value,
                      "the type finds the holder with no name");
        const std::vector<float> a(32, 3.0f);
        const std::vector<float> b(32, 0.5f);
        const auto               sum = render(pair, 32, 0.0f, catenae::control<leveled_t, unit::level>(a),
                                              catenae::control<second, unit::level>(b));
        ASSERT_EQ(sum.size(), 64u);
        for (std::size_t n = 0; n < 32; ++n) {
            EXPECT_EQ(sum[2 * n], 0.5f * (3.0f * static_cast<float>(n)) + 0.5f * static_cast<float>(n)) << n;
        }
        // Each control drives its own holder: exchanged, the emit is at b and the overlay at a.
        const auto swapped = render(pair, 32, 0.0f, catenae::control<second, unit::level>(a),
                                    catenae::control<leveled_t, unit::level>(b));
        ASSERT_EQ(swapped.size(), 64u);
        for (std::size_t n = 0; n < 32; ++n) {
            EXPECT_EQ(swapped[2 * n], 0.5f * (0.5f * static_cast<float>(n)) + 3.0f * static_cast<float>(n)) << n;
        }

        // Both named: each by its name, and the type finds neither (the compile-fail battery).
        constexpr auto both = catenae::name<first>(catenae::emit{leveled_t{}}) | catenae::gain<float, 2>{0.5f, 0}
                              | catenae::name<second>(catenae::overlay{leveled_t{}});
        const auto named_sum =
            render(both, 32, 0.0f, catenae::control<first, unit::level>(a), catenae::control<second, unit::level>(b));
        EXPECT_EQ(named_sum, sum);
    }


    // @relation(CAT-CHAIN-016, CAT-CHAIN-023, CAT-CONTROL-003, scope=function)
    TEST(held_type, ATypeFindsOneStageOrIsRefused) {
        // A stage named by a held type, beside the holder with no name: the type would find one by
        // its name and the other by what it holds, so it finds neither (the compile-fail battery).
        // The chain is still a chain, each of the two reached by position, and a control, which
        // only the named stage takes, still reaches it.
        constexpr auto metered = catenae::tap{meter_t{}} | catenae::name<meter_t>(swept_t{});
        static_assert(std::is_same<decltype(metered.stage<0>()), const catenae::tap<2, meter_t>&>::value, "the tap");
        static_assert(std::is_same<decltype(metered.stage<1>()), const catenae::named<meter_t, swept_t>&>::value,
                      "the stage named by the analyzer's type");
        const std::vector<float> level(16, 2.0f);
        const auto               scaled = render(metered, 16, 1.0f, catenae::control<meter_t, unit::level>(level));
        ASSERT_EQ(scaled.size(), 32u);
        EXPECT_EQ(scaled[0], 0.0f); // swept is a frame late
        EXPECT_EQ(scaled[2], 2.0f);

        // The remedy, a name for the holder: then the type finds the stage it names, and the
        // holder answers to its own name alone.
        constexpr auto probed = catenae::name<first>(catenae::tap{meter_t{}}) | catenae::name<meter_t>(swept_t{});
        static_assert(std::is_same<decltype(probed.stage<meter_t>()), const catenae::named<meter_t, swept_t>&>::value,
                      "the stage named by the analyzer's type");
        EXPECT_EQ(static_cast<const void*>(&probed.stage<meter_t>()), static_cast<const void*>(&probed.stage<1>()));
        EXPECT_EQ(static_cast<const void*>(&probed.stage<first>()), static_cast<const void*>(&probed.stage<0>()));
        EXPECT_EQ(render(probed, 16, 1.0f, catenae::control<meter_t, unit::level>(level)), scaled);

        constexpr auto ahead =
            delay3_t{} | catenae::name<first>(catenae::emit{counter_t{}}) | catenae::name<counter_t>(delay7_t{});
        EXPECT_EQ(ahead.latency_before<counter_t>().nominal, 3.0f);
        EXPECT_EQ(ahead.latency_before<first>().nominal, 3.0f);
        EXPECT_EQ(static_cast<const void*>(&ahead.stage<counter_t>()), static_cast<const void*>(&ahead.stage<2>()));

        // A holder inside a holder is not among the outer chain's members, so the outer chain asks
        // the inner one, where the same rule holds: with the tap named, the stage named by its
        // analyzer's type is 7 + 3 frames in.
        constexpr auto inner = delay7_t{}
                               | catenae::with_chunk<4>(catenae::name<first>(catenae::tap{meter_t{}}) | delay3_t{}
                                                        | catenae::name<meter_t>(swept_t{}));
        EXPECT_EQ(inner.latency_before<meter_t>().nominal, 10.0f);

        // A direct member of the type, and a stage with a control named by it inside a holder: the
        // member is the one a lookup finds, as it was.
        constexpr auto direct = delay3_t{} | catenae::with_chunk<4>(delay7_t{} | catenae::name<delay3_t>(swept_t{}));
        EXPECT_EQ(direct.latency_before<delay3_t>().nominal, 0.0f);
        EXPECT_EQ(static_cast<const void*>(&direct.stage<delay3_t>()), static_cast<const void*>(&direct.stage<0>()));

        // A holder with no name, and a stage with a control named by what it holds inside another
        // holder: a call's control reaches that stage, and so does latency_before<T>(), as they
        // did; the holder is not found by what it holds (the compile-fail battery), so the type is
        // one stage to all three. Named, the holder is found by its name.
        constexpr auto beside =
            catenae::emit{counter_t{}} | catenae::with_chunk<64>(delay7_t{} | catenae::name<counter_t>(swept_t{}));
        EXPECT_EQ(beside.latency_before<counter_t>().nominal, 7.0f);
        const auto     swept_alone = render(beside, 16, 0.0f, catenae::control<counter_t, unit::level>(level));
        constexpr auto sourced     = catenae::name<first>(catenae::emit{counter_t{}})
                                 | catenae::with_chunk<64>(delay7_t{} | catenae::name<counter_t>(swept_t{}));
        EXPECT_EQ(sourced.latency_before<counter_t>().nominal, 7.0f);
        EXPECT_EQ(sourced.latency_before<first>().nominal, 0.0f);
        EXPECT_EQ(static_cast<const void*>(&sourced.stage<first>()), static_cast<const void*>(&sourced.stage<0>()));
        EXPECT_EQ(render(sourced, 16, 0.0f, catenae::control<counter_t, unit::level>(level)), swept_alone);

        // A holder that takes the control itself is the stage the call reaches, and is found.
        constexpr auto own = delay3_t{} | catenae::emit{leveled_t{}} | delay7_t{};
        EXPECT_EQ(static_cast<const void*>(&own.stage<leveled_t>()), static_cast<const void*>(&own.stage<1>()));
        EXPECT_EQ(own.latency_before<leveled_t>().nominal, 3.0f);
    }


    // @relation(CAT-EMIT-006, CAT-OVERLAY-006, CAT-STAGE-014, CAT-CHAIN-020, scope=function)
    TEST(held_type, AHolderOfAGeneratorHasItsDesign) {
        using emit_t    = catenae::emit<2, tone_t>;
        using overlay_t = catenae::overlay<2, tone_t>;
        using design_t  = tone_t::design_type;

        static_assert(std::is_same<emit_t::design_type, design_t>::value, "the generator's design_type");
        static_assert(std::is_same<overlay_t::design_type, design_t>::value, "the generator's design_type");
        static_assert(std::is_constructible<emit_t, const design_t&>::value, "made from one");
        static_assert(std::is_constructible<overlay_t, const design_t&>::value, "made from one");
        static_assert(!std::is_convertible<const design_t&, emit_t>::value, "explicitly");
        static_assert(std::is_same<decltype(std::declval<const emit_t&>().design()),
                                   decltype(std::declval<const tone_t&>().design())>::value,
                      "the generator's design(), as it returns it");
        static_assert(
            std::is_void<decltype(std::declval<overlay_t&>().set_design(std::declval<const design_t&>()))>::value,
            "set_design() returns nothing");
        static_assert(noexcept(std::declval<const emit_t&>().design())
                          && noexcept(std::declval<emit_t&>().set_design(std::declval<const design_t&>())),
                      "neither can fail");
        static_assert(is_as_its_held<emit_t, tone_t> && is_as_its_held<overlay_t, tone_t>
                          && is_as_its_held<catenae::emit<2, counter_t>, counter_t>
                          && is_as_its_held<catenae::emit<2, leveled_t>, leveled_t>
                          && is_as_its_held<catenae::overlay<2, leveled_t>, leveled_t>,
                      "a holder is as what it holds");

        // Whole or not at all: a generator with no design, or with part of one, gives none.
        static_assert(has_no_design<catenae::emit<2, counter_t>, int>, "no design");
        static_assert(has_no_design<catenae::emit<1, held_type_test::read_only>, int>, "no set_design()");
        static_assert(has_no_design<catenae::emit<1, held_type_test::another_type>, int>, "a design() of another type");
        static_assert(has_no_design<catenae::emit<1, held_type_test::can_fail>, int>, "a set_design() that can fail");
        static_assert(has_no_design<catenae::overlay<1, held_type_test::read_only>, int>, "no set_design()");

        // Made from a design: the holder of the generator that design makes, in a constant expression.
        constexpr design_t    lower{440.0 / 48000.0, 0.25f, 0.0};
        constexpr design_t    higher = lower.with_frequency(880.0 / 48000.0);
        constexpr emit_t      made{higher};
        static constexpr auto k_made = catenae::chain(emit_t{higher});
        EXPECT_EQ(render(k_made, 96, 0.0f), render(catenae::chain(catenae::emit{tone_t{higher}}), 96, 0.0f));
        EXPECT_EQ(render(catenae::chain(overlay_t{higher}), 96, 0.0f), render(k_made, 96, 0.0f));
        static_assert(sizeof(made) == sizeof(tone_t), "a constant");

        // apply_design<G>(chain, design) is the generator's set_design(design).
        auto retuned = catenae::chain(catenae::emit{tone_t{lower}});
        catenae::apply_design<tone_t>(retuned, retuned.stage<tone_t>().design().with_frequency(880.0 / 48000.0));
        EXPECT_EQ(render(retuned, 96, 0.0f), render(k_made, 96, 0.0f));
        auto retuned_by_member = catenae::chain(catenae::emit{tone_t{lower}});
        retuned_by_member.stage<tone_t>().set_design(higher);
        EXPECT_EQ(render(retuned_by_member, 96, 0.0f), render(k_made, 96, 0.0f));

        // The design is given as its own type: no conversion to it competes with a constructor of
        // the generator's own, so each expression picks the constructor it picked.
        using held_type_test::converted;
        EXPECT_EQ((catenae::emit<1, converted>(5.0).generator().how), 2);
        EXPECT_EQ((catenae::emit<1, converted>{5.0}.generator().how), 2);
        EXPECT_EQ((catenae::emit<1, converted>(5).generator().how), 1);
        EXPECT_EQ((catenae::overlay<1, converted>(5.0).generator().how), 2);
    }


    // @relation(CAT-EMIT-006, CAT-OVERLAY-006, scope=function)
    TEST(held_type, AHolderMadeFromADesignIsAtTheDefaultSeed) {
        using emit_t = catenae::emit<2, noise_t>;
        constexpr noise_t::design_type quiet{0.25f};
        constexpr noise_t::design_type loud{0.5f};
        constexpr std::uint32_t        seed = 12345;

        // Made from a design alone: the generator its own constructor makes, at its default seed.
        const auto from_design = render(catenae::chain(emit_t{quiet}), 64, 0.0f);
        EXPECT_EQ(from_design, render(catenae::chain(catenae::emit{noise_t{quiet}}), 64, 0.0f));
        EXPECT_NE(from_design, render(catenae::chain(catenae::emit{noise_t{quiet, seed}}), 64, 0.0f));
        EXPECT_EQ(render(catenae::chain(catenae::overlay<2, noise_t>{quiet}), 64, 0.0f), from_design);

        // set_design() is the generator's own, which keeps its seed.
        auto seeded = catenae::chain(catenae::emit{noise_t{quiet, seed}});
        catenae::apply_design<noise_t>(seeded, loud);
        EXPECT_EQ(render(seeded, 64, 0.0f), render(catenae::chain(catenae::emit{noise_t{loud, seed}}), 64, 0.0f));
    }


    // @relation(CAT-TAP-006, CAT-STAGE-014, CAT-CHAIN-020, scope=function)
    TEST(held_type, ATapHasItsAnalyzersDesign) {
        using tap_t    = catenae::tap<2, ppm_t>;
        using design_t = ppm_t::design_type;

        static_assert(std::is_same<tap_t::design_type, design_t>::value, "the analyzer's design_type");
        static_assert(std::is_constructible<tap_t, const design_t&>::value, "made from one");
        static_assert(!std::is_convertible<const design_t&, tap_t>::value, "explicitly");
        static_assert(std::is_void<decltype(std::declval<tap_t&>().set_design(std::declval<const design_t&>()))>::value,
                      "set_design() returns nothing");
        static_assert(noexcept(std::declval<const tap_t&>().design())
                          && noexcept(std::declval<tap_t&>().set_design(std::declval<const design_t&>())),
                      "neither can fail");
        static_assert(is_as_its_held<tap_t, ppm_t> && is_as_its_held<catenae::tap<2, meter_t>, meter_t>
                          && is_as_its_held<catenae::tap<2, loudness_t>, loudness_t>,
                      "a tap is as what it holds");

        // Whole or not at all: a meter with no design has none, and neither has the loudness
        // meter, whose design_type is its weighting's and which is not made from one.
        static_assert(has_no_design<catenae::tap<2, meter_t>, design_t>, "no design");
        static_assert(names_a_design<loudness_t>::value, "the loudness meter names a design_type");
        static_assert(has_no_design<catenae::tap<2, loudness_t>, loudness_t::design_type>, "and its tap none");

        // Made from a design, and given another through the chain: the analyzer's own.
        const auto fast = ppm_t::design_type::from_spec(catenae::ebu_ppm(48000.0));
        const auto slow = ppm_t::design_type::from_spec(catenae::ebu_ppm(96000.0));
        ASSERT_TRUE(fast.has_value() && slow.has_value());
        auto strip = catenae::gain<float, 2>{0.5f, 0} | tap_t{*fast};
        EXPECT_EQ(sizeof(strip.stage<ppm_t>()), sizeof(ppm_t));
        const ppm_t before = strip.stage<ppm_t>().analyzer();
        catenae::apply_design<ppm_t>(strip, *slow);
        ppm_t expected{*fast};
        expected.set_design(*slow);
        EXPECT_EQ(std::memcmp(&strip.stage<ppm_t>().analyzer(), &expected, sizeof(ppm_t)), 0);
        EXPECT_NE(std::memcmp(&strip.stage<ppm_t>().analyzer(), &before, sizeof(ppm_t)), 0);
    }

} // namespace
