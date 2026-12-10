/// @file canceller_fingerprints.h
/// @brief The canceller's pins: its residual and estimate over the cancellers' fingerprint corpus,
/// FNV-1a-64, per scene and format.
//
// Copyright 2026 Timothy Place
//
// Each pin is MuTap's: `fd_kalman` and `fdaf` are its committed lines
// (tests/fingerprints/linux-gcc.txt at c6ce7a7, and its Clang, sanitizer and MSVC rows), and the
// narrowband, prior and smoothed scenes are its partitioned_fdkf's and partitioned_fdaf's lines
// over the corpus and the scenes tests/support/cancellers/fingerprint_corpus.h adds, printed
// through MuTap's own classes by docs/sketches/cancellers/oracle/scenes.sh on 2026-12-10 (x86-64
// Linux, GCC 13). catenae's canceller writes them bit for bit, its designs given as the tables
// those lines ran: the battery prints each as a "[ pin canceller ]" line. A pin moves only in a
// change that means to move the numbers, its new value taken from the battery's own output.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLER_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_CANCELLER_FINGERPRINTS_H

#include <cstdint>

namespace catenae_test {

    namespace cancellers {

        /// One scene's pins.
        struct canceller_pin {
            const char*   scene;
            std::uint64_t in_float;
            std::uint64_t in_double;
        };

        /// MuTap's corpus at its preset of block 256 and 48 kHz.
        inline constexpr canceller_pin pin_fd_kalman{"fd_kalman", 0x33877d1baf1a8cd9ull, 0x0faee0744cebdca7ull};

        /// The narrowband scene at the same preset, its guard on in both formats.
        inline constexpr canceller_pin pin_narrowband{"fd_kalman_narrowband", 0x5ad3561737a32558ull,
                                                      0x134259da147bfcbfull};

        /// The corpus in blocks of 128 at the preset of 16 kHz: the novelty discount and the decay
        /// prior.
        inline constexpr canceller_pin pin_prior{"fd_kalman_prior", 0x9e4a84ed8bdad8b8ull, 0x28cf10b5e004d84aull};

        /// MuTap's corpus through its NLMS core at block 256 with 8 partitions, its defaults with
        /// the IPC scaling the step, a freeze threshold of 0.1 and a transient gate of 8.
        inline constexpr canceller_pin pin_fdaf{"fdaf", 0xa50687b41075b0f7ull, 0x8f01cc678932755eull};

        /// The corpus in blocks of 128 through the NLMS core with its power smoothed by 0.9, its
        /// gradient unconstrained, a step of 0.3, the coherence smoothed by 0.9, the IPC scaling
        /// the step, a freeze threshold of 0.05 and a transient gate of 4.
        inline constexpr canceller_pin pin_fdaf_smoothed{"fdaf_smoothed", 0x9d5c1288bb311440ull, 0x000fe311c163ec72ull};

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLER_FINGERPRINTS_H
