/// @file test_frequency.cpp
/// @brief `cycles_per_sample` and `fraction_of_nyquist` (include/catenae/frequency.h).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstdint>
#include <cstring>
#include <type_traits>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/emit.h"
#include "catenae/frequency.h"
#include "catenae/oscillator.h"
#include "catenae/svf_design.h"
#include "catenae/tone.h"
#include "catenae/unit.h"

namespace {

    using catenae::cycles_per_sample;
    using catenae::fraction_of_nyquist;

    /// Whether two values of one type are one value, without `==` (-Wfloat-equal).
    template <typename T>
    constexpr bool same(T a, T b) noexcept {
        return !(a < b) && !(a > b);
    }

    /// A value the compiler cannot fold: the functions are run, not evaluated.
    template <typename T>
    T opaque(T value) noexcept {
        volatile T held = value;
        return held;
    }

    /// A value's bits.
    std::uint32_t bits(float value) noexcept {
        std::uint32_t b = 0;
        std::memcpy(&b, &value, sizeof b);
        return b;
    }

    std::uint64_t bits(double value) noexcept {
        std::uint64_t b = 0;
        std::memcpy(&b, &value, sizeof b);
        return b;
    }

    /// The rates the tests are run at, and frequencies across each one's band and past it.
    constexpr std::array<unsigned, 8> k_rates{8000u, 16000u, 22050u, 44100u, 48000u, 88200u, 96000u, 192000u};
    constexpr std::array<double, 9>   k_parts{0.0, 1.0 / 4800.0, 0.011, 0.25, 1.0 / 3.0, 0.5, 0.731, 1.0, -0.125};

    // @relation(CAT-FREQUENCY-001, scope=function)
    TEST(frequency, CyclesPerSampleIsTheQuotient) {
        static_assert(same(cycles_per_sample(440.0, 48000), 440.0 / 48000.0), "the quotient, in double");
        static_assert(same(cycles_per_sample(440.0f, 48000), 440.0f / 48000.0f), "the quotient, in float");
        static_assert(same(cycles_per_sample(24000.0, 48000), 0.5), "1/2 at Nyquist");
        static_assert(same(cycles_per_sample(22050.0f, 44100u), 0.5f), "1/2 at Nyquist, in float");
        static_assert(same(cycles_per_sample(0.0, 48000), 0.0), "0 at 0 Hz");
        static_assert(std::is_same<decltype(cycles_per_sample(440.0, 48000)), double>::value, "a double's is a double");
        static_assert(std::is_same<decltype(cycles_per_sample(440.0f, 48000.0)), float>::value, "a float's is a float");
        static_assert(noexcept(cycles_per_sample(440.0f, 48000u)), "it cannot fail");

        for (const unsigned rate : k_rates) {
            for (const double part : k_parts) {
                const double hz    = part * rate;
                const double wide  = cycles_per_sample(opaque(hz), opaque(rate));
                const float  small = cycles_per_sample(opaque(static_cast<float>(hz)), opaque(rate));
                ASSERT_EQ(bits(wide), bits(hz / static_cast<double>(rate))) << hz << " at " << rate;
                ASSERT_EQ(bits(small), bits(static_cast<float>(hz) / static_cast<float>(rate))) << hz << " at " << rate;
            }
        }

        // A design and a spec made through it are the ones the quotient made.
        constexpr auto by_name = catenae::tone_design<float>{}.with_frequency(cycles_per_sample(440.0, 48000));
        static_assert(same(by_name.frequency, 440.0 / 48000.0), "a tone's design takes a double's");
        constexpr auto corner = catenae::svf_spec<float>{}.with_frequency(cycles_per_sample(200.0f, 48000));
        static_assert(same(corner.frequency, 200.0f / 48000.0f), "a float spec takes a float's");
    }


    // @relation(CAT-FREQUENCY-002, scope=function)
    TEST(frequency, FractionOfNyquistIsTwiceIt) {
        static_assert(same(fraction_of_nyquist(440.0, 48000), 880.0 / 48000.0), "twice the frequency over the rate");
        static_assert(same(fraction_of_nyquist(440.0f, 48000), 880.0f / 48000.0f), "the same, in float");
        static_assert(same(fraction_of_nyquist(24000.0, 48000), 1.0), "1 at Nyquist");
        static_assert(same(fraction_of_nyquist(22050.0f, 44100u), 1.0f), "1 at Nyquist, in float");
        static_assert(same(fraction_of_nyquist(-12000.0f, 48000), -0.5f), "through zero, as a control goes");
        static_assert(std::is_same<decltype(fraction_of_nyquist(440.0, 48000)), double>::value, "a double's");
        static_assert(std::is_same<decltype(fraction_of_nyquist(440.0f, 48000.0)), float>::value, "a float's");
        static_assert(noexcept(fraction_of_nyquist(440.0f, 48000u)), "it cannot fail");

        for (const unsigned rate : k_rates) {
            for (const double part : k_parts) {
                const double hz    = part * rate;
                const float  hz_f  = static_cast<float>(hz);
                const double wide  = fraction_of_nyquist(opaque(hz), opaque(rate));
                const float  small = fraction_of_nyquist(opaque(hz_f), opaque(rate));
                ASSERT_EQ(bits(wide), bits((hz + hz) / static_cast<double>(rate))) << hz << " at " << rate;
                ASSERT_EQ(bits(small), bits((hz_f + hz_f) / static_cast<float>(rate))) << hz << " at " << rate;
                // One frequency in the two units: twice the other, to the bit.
                ASSERT_EQ(bits(wide), bits(2.0 * cycles_per_sample(opaque(hz), opaque(rate)))) << hz << " at " << rate;
                ASSERT_EQ(bits(small), bits(2.0f * cycles_per_sample(opaque(hz_f), opaque(rate))))
                    << hz << " at " << rate;
            }
        }
    }


    // @relation(CAT-FREQUENCY-001, CAT-FREQUENCY-002, scope=function)
    TEST(frequency, TheTwoUnitsAreOneFrequencyToAnOscillator) {
        // 750 Hz at 48 kHz is 1/64 of a cycle a frame, a word both conversions make exactly: the
        // oscillator whose design is the one and the oscillator whose control is the other are
        // the same oscillator, bit for bit.
        using free_t            = catenae::oscillator<double, 1>;
        using controlled_t      = catenae::oscillator<double, 1, catenae::oscillator_control::frequency>;
        constexpr unsigned rate = 48000u;
        constexpr double   hz   = 750.0;
        constexpr auto     saw  = catenae::oscillator_design<double>{}.with_amplitude(0.5);

        constexpr auto free = catenae::chain(catenae::emit{free_t{saw.with_frequency(cycles_per_sample(hz, rate))}});
        constexpr auto controlled = catenae::chain(catenae::emit{controlled_t{saw}});

        catenae::memory_of<decltype(free)>       free_memory{};
        catenae::memory_of<decltype(controlled)> controlled_memory{};
        free.reset(free_memory.state);
        controlled.reset(controlled_memory.state);

        std::array<double, 256> want{};
        std::array<double, 256> got{};
        std::array<double, 256> control{};
        control.fill(fraction_of_nyquist(opaque(hz), opaque(rate)));
        free.process(free_memory, want, want);
        controlled.process(controlled_memory, got, got,
                           catenae::control<controlled_t, catenae::unit::frequency>(control));
        EXPECT_EQ(std::memcmp(want.data(), got.data(), sizeof want), 0);
        EXPECT_NE(want[3], want[4]) << "a saw that moves";
    }


    // @relation(CAT-FREQUENCY-003, scope=function)
    TEST(frequency, ARateIsAnyNumber) {
        // What a host hands over: an unsigned, an int, a double, a float, none a constant, each
        // converted inside and none warned of under the battery's warning sets.
        const unsigned      as_unsigned = opaque(44100u);
        const int           as_int      = opaque(44100);
        const std::uint32_t as_word     = opaque(std::uint32_t{44100});
        const double        as_double   = opaque(44100.0);
        const float         as_float    = opaque(44100.0f);
        const float         want        = 1000.0f / 44100.0f;
        EXPECT_EQ(bits(cycles_per_sample(1000.0f, as_unsigned)), bits(want));
        EXPECT_EQ(bits(cycles_per_sample(1000.0f, as_int)), bits(want));
        EXPECT_EQ(bits(cycles_per_sample(1000.0f, as_word)), bits(want));
        EXPECT_EQ(bits(cycles_per_sample(1000.0f, as_double)), bits(want));
        EXPECT_EQ(bits(cycles_per_sample(1000.0f, as_float)), bits(want));
        EXPECT_EQ(bits(fraction_of_nyquist(1000.0f, as_unsigned)), bits(2000.0f / 44100.0f));
        EXPECT_EQ(bits(fraction_of_nyquist(1000.0f, as_double)), bits(2000.0f / 44100.0f));
        EXPECT_EQ(bits(cycles_per_sample(1000.0, as_unsigned)), bits(1000.0 / 44100.0));
        EXPECT_EQ(bits(cycles_per_sample(1000.0, as_float)), bits(1000.0 / 44100.0));
        EXPECT_EQ(bits(fraction_of_nyquist(1000.0, as_int)), bits(2000.0 / 44100.0));

        // A rate that is not whole is taken as it is, in hertz's type.
        EXPECT_EQ(bits(cycles_per_sample(1000.0, opaque(44099.5))), bits(1000.0 / 44099.5));
        EXPECT_EQ(bits(cycles_per_sample(1000.0f, opaque(44099.5))), bits(1000.0f / 44099.5f));
    }

} // namespace
