/// @file test_named.cpp
/// @brief `named<Name, Stage>`: a stage a chain finds by a name, at the stage's size and bits
/// (include/catenae/named.h).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstddef>
#include <type_traits>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/oversample.h"
#include "catenae/peak_meter.h"
#include "catenae/stft.h"
#include "catenae/tap.h"
#include "catenae_test/harness.h"

namespace {

    using gain_t  = catenae::gain<float, 2>;
    using trim_t  = catenae::named<struct trim_name, gain_t>;
    using fader_t = catenae::named<struct fader_name, gain_t>;
    using meter_t = catenae::peak_meter<float, 2, 16>;

    // A named stage is its stage, to the contract and to the byte.
    // @relation(CAT-NAMED-001, scope=function)
    TEST(named, IsItsStage) {
        using plain = catenae::stage_traits<gain_t>;
        using mine  = catenae::stage_traits<trim_t>;
        static_assert(mine::opted_in && mine::is_frame_synchronous && mine::is_in_place == plain::is_in_place,
                      "a stage as the gain is");
        static_assert(std::is_same<mine::input_port, plain::input_port>::value
                          && std::is_same<mine::output_port, plain::output_port>::value,
                      "the gain's ports");
        static_assert(std::is_same<catenae::state_of<trim_t>, catenae::state_of<gain_t>>::value
                          && std::is_same<catenae::workspace_of<trim_t>, catenae::workspace_of<gain_t>>::value,
                      "the gain's state and workspace");
        static_assert(mine::rate_ratio == plain::rate_ratio && mine::input_group == plain::input_group
                          && mine::exact_latency == plain::exact_latency,
                      "the gain's numbers");
        static_assert(sizeof(trim_t) == sizeof(gain_t) && std::is_trivially_copyable<trim_t>::value,
                      "the gain's size, a plain constant");
        static_assert(std::is_same<trim_t::name_type, trim_name>::value
                          && std::is_same<trim_t::stage_type, gain_t>::value,
                      "what it is named and what it is");
        // Empty stages stay empty, and a stage with a reset of its own resets as it did.
        static_assert(std::is_empty<catenae::named<struct late_name, catenae::delay<float, 2, 32>>>::value,
                      "an empty stage, named, is empty");
        static_assert(sizeof(catenae::named<struct low_name, catenae::biquad<float, 2, 1>>)
                          == sizeof(catenae::biquad<float, 2, 1>),
                      "the biquad's size");

        // What the traits say of the stage, they say of the named one.
        using twice_t = catenae::oversample<2, gain_t>;
        static_assert(catenae::is_chain<catenae::named<struct twice_name, twice_t>>::value
                          && !catenae::is_chain<trim_t>::value,
                      "a named chain is a chain, and a named gain is not");
        static_assert(catenae::is_size_exempt<catenae::named<struct twice_name, twice_t>>::value
                          && !catenae::is_size_exempt<trim_t>::value,
                      "nor is it exempt from a stage's size, as a named chain is");
        static_assert(catenae::holds_view<catenae::named<struct frames_name, catenae::stft<float, 512, 128, 1>>>::value
                          && !catenae::holds_view<trim_t>::value,
                      "a named stage holds a view when its stage does");

        const trim_t named_stage{0.5f, 8};
        EXPECT_TRUE(catenae_test::counts_are_exact(named_stage));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(named_stage, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(named_stage));

        // A chain of named stages is the chain of its stages: the same memory, the same bits.
        constexpr auto with_names = catenae::chain(trim_t{0.5f, 8}) | fader_t{0.25f, 0};
        constexpr auto without    = gain_t{0.5f, 8} | gain_t{0.25f, 0};
        static_assert(sizeof(with_names) == sizeof(without), "the configuration's size");
        static_assert(sizeof(catenae::memory_of<decltype(with_names)>) == sizeof(catenae::memory_of<decltype(without)>),
                      "the memory's size");
        catenae::memory_of<decltype(with_names)> a{};
        catenae::memory_of<decltype(without)>    b{};
        with_names.reset(a.state);
        without.reset(b.state);
        std::array<float, 64> in{};
        for (std::size_t i = 0; i < in.size(); ++i) {
            in[i] = 0.01f * static_cast<float>(i) - 0.3f;
        }
        std::array<float, 64> out_a{};
        std::array<float, 64> out_b{};
        with_names.process(a, in, out_a);
        without.process(b, in, out_b);
        EXPECT_EQ(out_a, out_b);
    }

    // Two stages of one type, each reached by its name.
    // @relation(CAT-NAMED-002, scope=function)
    TEST(named, AChainFindsAStageByItsName) {
        auto strip            = catenae::chain(trim_t{0.5f, 0}) | catenae::delay<float, 2, 4>{} | fader_t{0.25f, 0};
        using channel_strip_t = decltype(strip);
        static_assert(std::is_same<decltype(strip.stage<trim_name>()), trim_t&>::value
                          && std::is_same<decltype(strip.stage<fader_name>()), fader_t&>::value,
                      "the named stage, by its name");
        // By name, by the whole type and by position: one object.
        EXPECT_EQ(&strip.stage<trim_name>(), &strip.stage<0>());
        EXPECT_EQ(&strip.stage<fader_name>(), &strip.stage<2>());
        EXPECT_EQ(&strip.stage<fader_t>(), &strip.stage<2>());
        EXPECT_FLOAT_EQ(strip.stage<trim_name>().design().level, 0.5f);
        EXPECT_FLOAT_EQ(strip.stage<fader_name>().design().level, 0.25f);

        // A parameter set through one name changes that stage and no other.
        strip.stage<fader_name>().set_design(strip.stage<fader_name>().design().with_level(1.0f));
        EXPECT_FLOAT_EQ(strip.stage<2>().design().level, 1.0f);
        EXPECT_FLOAT_EQ(strip.stage<0>().design().level, 0.5f);

        // The same through the functions of the namespace (CAT-CHAIN-020).
        EXPECT_EQ(&catenae::stage<trim_name>(strip), &strip.stage<0>());
        catenae::apply_design<trim_name>(strip, catenae::stage<trim_name>(strip).design().with_level(0.125f));
        EXPECT_FLOAT_EQ(strip.stage<0>().design().level, 0.125f);
        EXPECT_FLOAT_EQ(strip.stage<2>().design().level, 1.0f);
        catenae::apply_design<trim_name>(strip, catenae::stage<trim_name>(strip).design().with_level(0.5f));

        // Its part of a state, by the same name; and through a constant chain.
        catenae::memory_of<channel_strip_t> memory{};
        strip.reset(memory.state);
        EXPECT_EQ(&channel_strip_t::stage_state<fader_name>(memory.state),
                  &channel_strip_t::stage_state<2>(memory.state));
        const channel_strip_t&                    fixed = strip;
        const catenae::state_of<channel_strip_t>& rest  = memory.state;
        static_assert(std::is_same<decltype(fixed.stage<trim_name>()), const trim_t&>::value, "const through const");
        EXPECT_EQ(&channel_strip_t::stage_state<trim_name>(rest), &channel_strip_t::stage_state<0>(rest));

        const std::array<float, 16> in{1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
                                       1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
        std::array<float, 16>       out{};
        strip.process(memory, in, out);
        EXPECT_FLOAT_EQ(out[0], 0.0f); // the delay's four frames
        EXPECT_FLOAT_EQ(out[8], 0.5f); // the trim's half, the fader now at 1
        EXPECT_FLOAT_EQ(out[15], 0.5f);

        // A stage with no name is still reached by its type, beside the named ones.
        EXPECT_EQ((&strip.stage<catenae::delay<float, 2, 4>>()), &strip.stage<1>());
    }

    // The stage's type, deduced by name<Name>(stage).
    // @relation(CAT-NAMED-003, scope=function)
    TEST(named, NameDeducesItsStage) {
        constexpr auto before = catenae::name<struct before_name>(catenae::tap{meter_t{}});
        static_assert(std::is_same<std::remove_const_t<decltype(before)>,
                                   catenae::named<before_name, catenae::tap<2, meter_t>>>::value,
                      "name<Name>(stage) is named<Name, Stage>");
        // Two meters of one type in one strip, each read by its name.
        constexpr auto metered = catenae::chain(catenae::name<struct in_name>(catenae::tap{meter_t{}}))
                                 | gain_t{0.5f, 0} | catenae::name<struct out_name>(catenae::tap{meter_t{}});
        using metered_t = decltype(metered);
        static_assert(metered_t::is_frame_synchronous && metered_t::is_in_place, "taps and a gain");
        catenae::memory_of<metered_t> memory{};
        metered.reset(memory.state);
        std::array<float, 32> in{};
        in.fill(0.5f);
        std::array<float, 32> out{};
        metered.process(memory, in, out);
        const auto& at_in  = metered_t::stage_state<in_name>(memory.state);
        const auto& at_out = metered_t::stage_state<out_name>(memory.state);
        EXPECT_FLOAT_EQ(at_in.latest[0], 0.5f); // a hop of 16 frames has ended
        EXPECT_FLOAT_EQ(at_out.latest[0], 0.25f);
        EXPECT_EQ(metered.stage<out_name>().analyzer().hop_frames, 16u);

        // From a stage already made, and from a designer's.
        const gain_t  level{0.125f, 0};
        const fader_t fader(level);
        EXPECT_FLOAT_EQ(fader.design().level, 0.125f);
    }

} // namespace
