/// @file test_units_q7_24.cpp
/// @brief `gain` and `convert` in Q7.24 (include/catenae/gain.h, include/catenae/convert.h), and
/// the chains that make a control of octaves with them, `offset` and `octaves_to_frequency`.
//
// Copyright 2026 Timothy Place

#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/catenae.h"
#include "catenae_test/harness.h"

namespace {

    using catenae::convert;
    using catenae::gain;
    using catenae::q31;
    using catenae::q4_27;
    using catenae::q7_24;

    constexpr std::int32_t k_octave = 1 << 24; ///< an octave in Q7.24
    constexpr std::int32_t k_unity  = 1 << 27; ///< unity in Q4.27
    constexpr std::int32_t k_max32  = std::numeric_limits<std::int32_t>::max();
    constexpr std::int32_t k_min32  = std::numeric_limits<std::int32_t>::min();


    // @relation(CAT-GAIN-005, scope=function)
    TEST(units_q7_24, GainScalesOctaves) {
        // A depth of 2 octaves for each, of a swing of +-1.5 octaves: +-3, rounded once, half up.
        constexpr gain<q7_24, 1>  depth{2 * k_unity, 0};
        gain<q7_24, 1>::state     st{};
        gain<q7_24, 1>::workspace ws{};
        depth.reset(st);
        const std::vector<std::int32_t> in = {3 * k_octave / 2, -3 * k_octave / 2, 1, -1, 100 * k_octave, k_min32};
        std::vector<std::int32_t>       out(in.size());
        EXPECT_EQ(depth.run(st, ws, catenae::span<const std::int32_t>(in), catenae::span<std::int32_t>(out)),
                  in.size());
        EXPECT_EQ(out[0], 3 * k_octave);
        EXPECT_EQ(out[1], -3 * k_octave);
        EXPECT_EQ(out[2], 2);
        EXPECT_EQ(out[3], -2);
        EXPECT_EQ(out[4], k_max32) << "200 octaves saturates at Q7.24's largest";
        EXPECT_EQ(out[5], k_min32);
        // Unity is the input, bit for bit.
        constexpr gain<q7_24, 1> unity{k_unity, 0};
        unity.reset(st);
        std::vector<std::int32_t> same(in.size());
        static_cast<void>(unity.run(st, ws, catenae::span<const std::int32_t>(in), catenae::span<std::int32_t>(same)));
        EXPECT_EQ(same, in);
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(gain<q7_24, 1>{3 * k_unity / 4, 64}));
    }


    // @relation(CAT-CONVERT-002, CAT-CONVERT-004, scope=function)
    TEST(units_q7_24, ConvertsToAndFromFloat) {
        using to_octaves   = convert<float, q7_24, 1>;
        using from_octaves = convert<q7_24, float, 1>;
        EXPECT_EQ(to_octaves::value(-5.5f), -11 * k_octave / 2);
        EXPECT_EQ(to_octaves::value(0x1.0p-25f), 1) << "half an LSB: up";
        EXPECT_EQ(to_octaves::value(-0x1.0p-25f), 0) << "-half an LSB: up, to 0";
        EXPECT_EQ(to_octaves::value(100.25f), 1681915904);
        EXPECT_EQ(to_octaves::value(128.0f), k_max32) << "saturated at +128 octaves";
        EXPECT_EQ(to_octaves::value(-128.0f), k_min32);
        EXPECT_EQ(to_octaves::value(-1000.0f), k_min32);
        EXPECT_EQ(to_octaves::value(std::numeric_limits<float>::quiet_NaN()), 0);
        EXPECT_EQ(from_octaves::value(-11 * k_octave / 2), -5.5f);
        EXPECT_EQ(from_octaves::value(1), 0x1.0p-24f);
        EXPECT_EQ(from_octaves::value(k_min32), -128.0f);
    }


    // @relation(CAT-CONVERT-005, CAT-CONVERT-006, scope=function)
    TEST(units_q7_24, ConvertsAmongTheFixedFormats) {
        // A q31 signal on [-1, 1) as octaves: a wider fraction to a narrower one, half up.
        EXPECT_EQ((convert<q31, q7_24, 1>::value(1 << 30)), k_octave / 2);
        EXPECT_EQ((convert<q31, q7_24, 1>::value(64)), 1) << "half a Q7.24 LSB: up";
        EXPECT_EQ((convert<q31, q7_24, 1>::value(63)), 0);
        EXPECT_EQ((convert<q31, q7_24, 1>::value(k_min32)), -k_octave);
        // Octaves as q31: an exact shift, saturated at +-1.
        EXPECT_EQ((convert<q7_24, q31, 1>::value(k_octave / 4)), 1 << 29);
        EXPECT_EQ((convert<q7_24, q31, 1>::value(k_octave)), k_max32);
        EXPECT_EQ((convert<q7_24, q31, 1>::value(-2 * k_octave)), k_min32);
        // And Q4.27: an exact shift up, saturated at +-16; half up down.
        EXPECT_EQ((convert<q7_24, q4_27, 1>::value(3 * k_octave)), 3 * k_unity);
        EXPECT_EQ((convert<q7_24, q4_27, 1>::value(16 * k_octave)), k_max32);
        EXPECT_EQ((convert<q4_27, q7_24, 1>::value(-3 * k_unity)), -3 * k_octave);
        EXPECT_EQ((convert<q4_27, q7_24, 1>::value(4)), 1) << "half a Q7.24 LSB: up";
        static_assert(!catenae::stage_traits<convert<q31, q7_24, 1>>::is_in_place, "two ports");
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(convert<q31, q7_24, 2>{}));
    }


    // @relation(CAT-OFFSET-001, CAT-OCTAVES-001, CAT-OCTAVES-002, scope=function)
    TEST(units_q7_24, ChainsMakeAControlOfOctaves) {
        // A tone of +-1 swung by 2 octaves about 5 octaves below Nyquist, as a frequency.
        constexpr auto lfo = catenae::emit{catenae::tone<float, 1>{1.0 / 64.0, 1.0f}} | gain<float, 1>{2.0f, 0}
                             | catenae::offset<float, 1>{-5.0f} | catenae::octaves_to_frequency<float>{};
        static_assert(std::is_same<catenae::stage_traits<decltype(lfo)>::output_port,
                                   catenae::control_port<float, catenae::unit::frequency>>::value,
                      "the chain ends in a control");
        const std::size_t  frames = 64;
        std::vector<float> clock(frames);
        std::vector<float> c(frames);
        auto               m = std::make_unique<catenae::memory_of<decltype(lfo)>>();
        lfo.reset(m->state);
        EXPECT_EQ(lfo.process(*m, catenae::span<const float>(clock), catenae::span<float>(c)), frames);
        for (std::size_t i = 0; i < frames; ++i) {
            const double o = 2.0 * std::sin(2.0 * 3.14159265358979323846 * static_cast<double>(i) / 64.0) - 5.0;
            EXPECT_NEAR(static_cast<double>(c[i]) / std::exp2(o), 1.0, 1e-5) << "frame " << i;
        }
        // The same in fixed point, from a q31 signal: octaves at 1 an octave per full scale.
        constexpr auto fixed_lfo = convert<q31, q7_24, 1>{} | gain<q7_24, 1>{2 * k_unity, 0}
                                   | catenae::offset<q7_24, 1>{-5 * k_octave} | catenae::octaves_to_frequency<q7_24>{};
        static_assert(std::is_same<catenae::stage_traits<decltype(fixed_lfo)>::output_port,
                                   catenae::control_port<q31, catenae::unit::frequency>>::value,
                      "a frequency in q31");
        const std::vector<std::int32_t> swing = {0, 1 << 30, -(1 << 30), k_max32, k_min32};
        std::vector<std::int32_t>       word(swing.size());
        auto                            fm = std::make_unique<catenae::memory_of<decltype(fixed_lfo)>>();
        fixed_lfo.reset(fm->state);
        EXPECT_EQ(fixed_lfo.process(*fm, catenae::span<const std::int32_t>(swing), catenae::span<std::int32_t>(word)),
                  swing.size());
        EXPECT_EQ(word[0], 1 << 26) << "-5 octaves: a 32nd of Nyquist";
        EXPECT_EQ(word[1], 1 << 27) << "-4";
        EXPECT_EQ(word[2], 1 << 25) << "-6";
        EXPECT_EQ(word[3], 1 << 28) << "q31's largest rounds to a whole octave: -3";
        EXPECT_EQ(word[4], 1 << 24) << "-7";
    }

} // namespace
