/// @file oscillator_fingerprints.h
/// @brief The oscillator's pins (tests/test_oscillator.cpp, ThePinsHold).
//
// Copyright 2026 Timothy Place
//
// catenae's own (docs/contracts/conventions.md, "Pins"): recorded from the battery's own output
// when the stage was written (GCC 13, glibc 2.39, x86-64, contraction off), and a row moves only
// in a change that means to move the numbers. A hosted battery prints every row as it runs (its
// "[ pin oscillator ]" lines), in this form. Each row is one run of the test's case of that name
// from reset in one call, 4096 frames of one channel: FNV-1a-64 of what it wrote in float and in
// double, one sample word a step.

#ifndef CATENAE_TESTS_SUPPORT_OSCILLATOR_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_OSCILLATOR_FINGERPRINTS_H

#include <cstdint>

namespace catenae_test {

    namespace oscillator_fingerprints {

        /// One case's pins.
        struct row {
            const char*   name; ///< the case, as the test names it
            std::uint64_t f32;  ///< FNV-1a-64 of its float output
            std::uint64_t f64;  ///< of its double output
        };

        inline constexpr row rows[] = {
            {"saw_440", 0x22be725a50bf888bull, 0x872b620648e6e3ceull},
            {"pulse_440", 0x86bb37b18b904213ull, 0x5a6c04e767c24f61ull},
            {"triangle_440", 0x1ba5056cbee15ba0ull, 0x76cf8b5b719d49dfull},
            {"sine_440", 0x2cc6f11a1bd4f369ull, 0x2fdc582e2d677aa6ull},
            {"saw_7040", 0x2cec9a3a56d2d4b9ull, 0xe3a7535a9a48a5edull},
            {"pulse_7040", 0x77e4bd7919ef785full, 0x0a3bbfc0309a1377ull},
            {"triangle_7040", 0xa1097fee5f5f3fdfull, 0xcf0db260d9dfbd42ull},
            {"sine_7040", 0x73deecef52381decull, 0xc71701e93c740bedull},
            {"saw_fm", 0xa5d116168c427afaull, 0xe155f4c43836b3faull},
            {"pulse_fm", 0x66364a8a0569dda3ull, 0x4675ac808a7843a6ull},
            {"triangle_fm", 0xcdd60873e9a537b5ull, 0xc81538f6534c0911ull},
            {"sine_fm", 0x107c70ff7126dca8ull, 0x10d4a0f2778fccd0ull},
            {"saw_sync", 0x1fe45ae73b6d6577ull, 0xd16c031f0beb850aull},
            {"pulse_sync", 0xf0075cfed7e758a2ull, 0xe5afcd367b4e5900ull},
            {"triangle_sync", 0x0602c35dff86caf0ull, 0xce8eb7b502cdf7d2ull},
            {"sine_sync", 0x8396e5349c38ec11ull, 0xd1a6f221b7dac022ull},
            {"saw_both", 0xcb95bf38010f67b3ull, 0xbe1e5cbea956efcbull},
            {"pulse_both", 0x5a268f3dd0c39004ull, 0x707b242ef20f9598ull},
            {"triangle_both", 0xd737265329fcb462ull, 0xa2bc2b2c96fc851eull},
            {"sine_both", 0x47234582e7b269bfull, 0x331a2ff40691f98eull},
            {"saw_backwards", 0x4de2eed8cf3c386eull, 0x3212958089996966ull},
            {"pulse_backwards", 0x2c52d5849efcb8baull, 0x72550fa39fa58554ull},
            {"triangle_backwards", 0xd48283ace3260c7cull, 0x9c877cb399b468e1ull},
            {"sine_backwards", 0x144aa86a92248976ull, 0xb4759129f418c649ull},
        };

    } // namespace oscillator_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_OSCILLATOR_FINGERPRINTS_H
