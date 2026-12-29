/// @file svf_fixed_fingerprints.h
/// @brief The fixed-point state-variable kernel's pins (tests/test_svf_fixed.cpp, TheKernelsPinsHold).
//
// Copyright 2026 Timothy Place
//
// catenae's own (docs/contracts/conventions.md, "Pins"): recorded from the battery's own output
// (GCC 13, x86-64), and a row moves only in a change that means to move the numbers. The battery
// prints every row as it runs (its "[ pin svf ]" lines), in this form. Each row is one run of the
// test's case of that name from reset, a frame at a time: FNV-1a-64 of each frame's output and
// then of every state it left, one word a step.

#ifndef CATENAE_TESTS_SUPPORT_SVF_FIXED_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_SVF_FIXED_FINGERPRINTS_H

#include <cstdint>

namespace catenae_test {

    namespace svf_fixed_fingerprints {

        /// One case's pins.
        struct row {
            const char*   name;  ///< the case, as the test names it
            std::uint64_t q15;   ///< FNV-1a-64 of its run in q15
            std::uint64_t q31;   ///< in q31
            std::uint64_t q4_27; ///< and in Q4.27
        };

        inline constexpr row rows[] = {
            {"peaks_6", 0x2a428ee797ea3e89ull, 0xc23b59724b6eaa63ull, 0xc23b59724b6eaa63ull},
            {"peak_8", 0xb549d3f7094dd77cull, 0xef5213b66a495153ull, 0xef5213b66a495153ull},
            {"morph_6", 0xb6487873aaf57b60ull, 0x185ea616dd0bec96ull, 0x185ea616dd0bec96ull},
        };

    } // namespace svf_fixed_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_SVF_FIXED_FINGERPRINTS_H
