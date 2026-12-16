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
// Linux, GCC 13). The three prewhitened scenes are its pem_afc's over the corpus, printed the same
// way; the speech cascade voices no window of the corpus, so the pitch search's arithmetic does not
// reach them. catenae's canceller writes them bit for bit, its designs given as the tables those
// lines ran: the battery prints each as a "[ pin canceller ]" line. `pem_afc`, over the residual
// alone as MuTap hashes it, is catenae's own since the pitch search went by transform, and
// `postfilter` and `aec_chain`, the suppressor over the corpus's residual and estimate and its
// chain, the canceller and the suppressor with its receive guard, since the suppressor took
// catenae's window and noise (docs/design/cancellers.md 12.8). Until then they were MuTap's
// committed lines, matched bit for bit: `pem_afc` at afd4027 (float 0x41ed5794c836d3cb, double
// 0xe67db00b2fcdb383), the two others at 6e8ebab (float 0x7a557fc331550802 and 0x561f957517fe5582,
// double 0xe4182824ccf6ce13 and 0x3c7a88ed8683fa85). They and `coupled_kalman`, catenae's own,
// MuTap having no coupled core, are what the battery printed on x86-64 Linux, GCC 13. A pin moves
// only in a change that means to move the numbers, its new value taken from the battery's own
// output.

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

        /// MuTap's corpus at its preset of hop 256 and 48 kHz.
        inline constexpr canceller_pin pin_fd_kalman{"fd_kalman", 0x33877d1baf1a8cd9ull, 0x0faee0744cebdca7ull};

        /// The narrowband scene at the same preset, its guard on in both formats.
        inline constexpr canceller_pin pin_narrowband{"fd_kalman_narrowband", 0x5ad3561737a32558ull,
                                                      0x134259da147bfcbfull};

        /// The corpus in hops of 128 at the preset of 16 kHz: the novelty discount and the decay
        /// prior.
        inline constexpr canceller_pin pin_prior{"fd_kalman_prior", 0x9e4a84ed8bdad8b8ull, 0x28cf10b5e004d84aull};

        /// MuTap's corpus through its NLMS core at hop 256 with 8 partitions, its defaults with
        /// the IPC scaling the step, a freeze threshold of 0.1 and a transient gate of 8.
        inline constexpr canceller_pin pin_fdaf{"fdaf", 0xa50687b41075b0f7ull, 0x8f01cc678932755eull};

        /// The corpus in hops of 128 through the NLMS core with its power smoothed by 0.9, its
        /// gradient unconstrained, a step of 0.3, the coherence smoothed by 0.9, the IPC scaling
        /// the step, a freeze threshold of 0.05 and a transient gate of 4.
        inline constexpr canceller_pin pin_fdaf_smoothed{"fdaf_smoothed", 0x9d5c1288bb311440ull, 0x000fe311c163ec72ull};

        /// MuTap's residual scene through its NLMS core at its defaults behind the speech
        /// prewhitening at its defaults (order 16, a ridge of 1e-4, a window of 1024 frames, lags of
        /// 32 to 400, a largest gain of 0.9 and a voicing of 0.3), hop 256 with 8 partitions: its
        /// residual alone.
        inline constexpr canceller_pin pin_pem_afc{"pem_afc", 0x54b99408c5489ec0ull, 0xe4ee68ac9a5b3319ull};

        /// The corpus through the Kalman core at its defaults behind the same speech prewhitening,
        /// hop 256 with 8 partitions.
        inline constexpr canceller_pin pin_pem_afc_kalman{"pem_afc_kalman", 0xcc542334bb27c675ull,
                                                          0xb8ec3e9358a59e2bull};

        /// The corpus in hops of 128 through the NLMS core with the IPC scaling the step, behind
        /// the plain prewhitening of order 12, a ridge of 1e-3 and a window of 1024 frames.
        inline constexpr canceller_pin pin_pem_afc_lpc{"pem_afc_lpc", 0x681e57ff247af050ull, 0x1ccf1792ad4756ceull};

        /// The corpus through the Kalman core behind the warped prewhitening of order 16, a ridge
        /// of 1e-4, a window of 1024 frames and a warping of 0.5, hop 256 with 8 partitions.
        inline constexpr canceller_pin pin_pem_afc_warped{"pem_afc_warped", 0x9480af88f71bfef6ull,
                                                          0xf24d5d59685e98daull};

        /// The suppressor at MuTap's echo preset, hop 256 and 48 kHz with a segment of 2048 frames
        /// and no guard, over the corpus's residual and estimate: its send.
        inline constexpr canceller_pin pin_postfilter{"postfilter", 0x64a5ef271c916788ull, 0x2880a0faf7e40d27ull};

        /// The chain at the same preset: the Kalman canceller's residual and estimate into the
        /// suppressor with its receive guard of 14 dB: its send.
        inline constexpr canceller_pin pin_aec_chain{"aec_chain", 0x4ec7f6b0afc4a5f4ull, 0xc8f32ae3a09cbab0ull};

        /// catenae's own: the coupled Kalman core of two references at MuTap's aec_chain_preset,
        /// the corpus's far end through the half-wave nonlinearity at 0.5 as its references.
        inline constexpr canceller_pin pin_coupled{"coupled_kalman", 0xa4c74e011f9338f6ull, 0x424882a422b05e5aull};

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLER_FINGERPRINTS_H
