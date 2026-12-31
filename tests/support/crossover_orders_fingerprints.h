/// @file crossover_orders_fingerprints.h
/// @brief The crossover's pins at the orders other than 4 and 8 (tests/test_crossover_orders_forms.cpp,
/// ThePinsHold and TheNumbersStatedHold).
//
// Copyright 2026 Timothy Place
//
// catenae's own (docs/contracts/conventions.md, "Pins"): recorded from the battery's own output when
// these orders were written (GCC 13, x86-64, contraction off), and a row moves only in a change that
// means to move the numbers. The battery prints every row as it runs (its "[ pin crossover orders ]"
// lines), in this form. Each is the run of crossover_fingerprints.h's, over four bands and one channel:
// 1,024 frames from reset with a new design after 300, which the moving form ramps to over 400,
// FNV-1a-64 of every band, one sample word a step, the designs tables of literal `g`.
// The numbers a design states are pinned beside them, to a part in 1,000 ("[ pin crossover orders numbers ]").

#ifndef CATENAE_TESTS_SUPPORT_CROSSOVER_ORDERS_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_CROSSOVER_ORDERS_FINGERPRINTS_H

#include <cstddef>
#include <cstdint>

namespace catenae_test {

    namespace crossover_orders_fingerprints {

        /// One order's pins.
        struct row {
            std::size_t   order;     ///< each crossover's
            std::uint64_t steps_f32; ///< FNV-1a-64 of the static form's float output
            std::uint64_t steps_f64; ///< of its double output
            std::uint64_t ramps_f32; ///< of the moving form's float output
            std::uint64_t ramps_f64; ///< of its double output
        };

        inline constexpr row rows[] = {
            {1, 0x9bf6bbfeea360253ull, 0xb9fe01cadf9917c2ull, 0x87955087ef711d5dull, 0xc9710b3899992939ull},
            {2, 0xc2bf39d6b8c7ca39ull, 0x788ad30ab1044da4ull, 0x37bfd2801403b56aull, 0xc2479f4e2ba9a142ull},
            {3, 0x59db7feb7f54e197ull, 0x6335653b056ab153ull, 0xacfbdaf83ed9f106ull, 0xdb1150beef4f1c1dull},
            {5, 0x3228110a1dce865cull, 0x51f7eb9da34af2e6ull, 0x72d5caa3a7fde9eeull, 0xe1ed365335ce6ecfull},
            {6, 0x8492ff520e00f3eaull, 0x7a2e8aebce28c84full, 0x901eb2976a2e60feull, 0x1201a52eb5f6e843ull},
            {7, 0x0fa5ec0dd53099ddull, 0xaf2369427d4d3e4cull, 0xbda850aef29cd42cull, 0xe71d99e3440e1862ull},
            {9, 0x7970c9fdb9e4068eull, 0x9fd9bc91d4f7a8dfull, 0x355fe30a82ad0fa3ull, 0xb559ce96191ac290ull},
            {10, 0xe291c4057a57543eull, 0x7be2debcb7d64455ull, 0x01565c1f75f9e531ull, 0x95181c9ac9a238d1ull},
            {11, 0x435c1f431336c68aull, 0x890faab33d03ff22ull, 0x0403277b1f9e3dcfull, 0x9ee4b88b16d45042ull},
            {12, 0x404a3ee9478a096full, 0xea3d658dcb04ec13ull, 0x492e853c803bad2aull, 0xadeacd53d0fe6f76ull},
            {13, 0x5742bc5c87fccf7eull, 0xd9a2f3788bd3a858ull, 0x2857f1e358aff3d3ull, 0x396f6b1955a077ceull},
            {14, 0xec57a78ef8ccdbd5ull, 0x73f0d5460685b9c3ull, 0x82b3e17430977e7bull, 0x45e493125de34aaeull},
            {15, 0x15a51fb67e86232bull, 0x08703890dc85e9ebull, 0xb6ce3db12c67c7a9ull, 0x51c1a8b043009e46ull},
            {16, 0x564b5e40f04a13b1ull, 0x7ea5361327e21191ull, 0x877ea03f56a8002aull, 0x10c5032d5d46ae9dull},
        };

        /// What four bands of one order a third of an octave apart about 1 kHz state.
        struct numbers {
            std::size_t order;         ///< each crossover's
            std::size_t tail_f32;      ///< the exact tail in float
            std::size_t practical_f32; ///< the practical one
            float       residue_f32;   ///< the residue
            std::size_t tail_f64;      ///< the exact tail in double, whose residue is one at every order
            std::size_t practical_f64; ///< the practical one
        };

        inline constexpr numbers stated[] = {
            {1, 1677, 156, 1.138e-35f, 13614, 156},      {2, 1820, 263, 1.898e-34f, 13795, 263},
            {3, 3508, 457, 5.838e-34f, 27445, 457},      {4, 2626, 440, 9.502e-34f, 19591, 440},
            {5, 5807, 866, 3.069e-33f, 44559, 866},      {6, 4076, 903, 2.6e-33f, 28162, 903},
            {7, 8477, 1606, 1.15e-32f, 62302, 1606},     {8, 5195, 1163, 8.604e-33f, 36580, 1163},
            {9, 11113, 2319, 2.897e-32f, 80092, 2319},   {10, 7007, 1895, 2.41e-32f, 45994, 1895},
            {11, 14304, 3559, 8.668e-32f, 98473, 3559},  {12, 8158, 2208, 5.243e-32f, 54573, 2208},
            {13, 17225, 4555, 1.94e-31f, 116603, 4555},  {14, 10303, 3229, 1.245e-31f, 64446, 3229},
            {15, 20984, 6354, 5.329e-31f, 135583, 6354}, {16, 11467, 3585, 2.769e-31f, 73046, 3585},
        };

    } // namespace crossover_orders_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CROSSOVER_ORDERS_FINGERPRINTS_H
