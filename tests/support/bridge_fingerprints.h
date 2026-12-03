/// @file bridge_fingerprints.h
/// @brief Bridge's pins (tests/test_bridge_reference.cpp, CAT-BRIDGE-005).
//
// Copyright 2026 Timothy Place
//
// First recorded from SampleRateTap at 4496888 with DspTap at 4b30a02, by a generator built out of
// tree (GCC 13, glibc 2.39, x86-64, contraction off), and from those commits
// again, identical, on 2026-12-03. catenae's own since (docs/contracts/conventions.md, "Pins"):
// a row moves only in a change that means to move the numbers. Each row is bridge in
// a direction at a profile, run from rest over 480 frames of the battery's reference input in one
// call of process(), then flushed (its taps' worth of zeros): the frames it wrote and FNV-1a-64
// of them in double, Q15 and Q31, one sample word per step; and FNV-1a-64 of its phase table's
// stored half in double, row by row.

#ifndef CATENAE_TESTS_SUPPORT_BRIDGE_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_BRIDGE_FINGERPRINTS_H

#include <cstddef>
#include <cstdint>

namespace catenae_test {

    namespace bridge_fingerprints {

        /// One converter's pins.
        struct row {
            std::uint32_t up;      ///< L
            std::uint32_t down;    ///< M
            std::size_t   profile; ///< 0 super_economy, 1 economy, 2 balanced, 3 transparent
            std::size_t   frames;  ///< the frames process() and flush() wrote
            std::uint64_t f64;     ///< FNV-1a-64 of its double output
            std::uint64_t q15;     ///< of its Q15 output
            std::uint64_t q31;     ///< of its Q31 output
            std::uint64_t rows;    ///< of its stored rows in double
        };

        /// Up, then down, at each profile in turn.
        constexpr row rows[8] = {
            {160, 147, 0, 553, 0x1c8bdd8d88629f8cu, 0x8a1033bfd859ca10u, 0xf52f0beaa705039cu, 0xc0b8038940d49b20u},
            {160, 147, 1, 564, 0x1f8cd11e9639da44u, 0xafadd6a25003574fu, 0xeacea64b63934798u, 0x6ceb1ed16ab221b5u},
            {160, 147, 2, 571, 0xa9742b7965080a91u, 0x06a4ca2da823a88cu, 0x22dd02282e1d50c6u, 0xa937cff581d59387u},
            {160, 147, 3, 627, 0xdfa7cca17c051b03u, 0xcbdee010e5d0b23eu, 0x8aef14e07fa06a62u, 0x71a43dc775c90794u},
            {147, 160, 0, 478, 0x564657d2071543c2u, 0xf87114f4255d683eu, 0xaebdeb979c83bc7eu, 0x6d619ea343e1acb2u},
            {147, 160, 1, 495, 0xdc2413d96bf75282u, 0x46ba4bd5bd4690cdu, 0x66d36e7d9314d28cu, 0x03efbd59b01a5afdu},
            {147, 160, 2, 513, 0x83a8097c67231b9eu, 0xad83be37f713f2c3u, 0xc0e99534582ce6d5u, 0xac3b229ebbfa9728u},
            {147, 160, 3, 611, 0xceacd627936b8470u, 0xe7b1d65742c9a1a5u, 0xac71fdd14a51accdu, 0xbd345bb836526141u},
        };

    } // namespace bridge_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_BRIDGE_FINGERPRINTS_H
