/// @file canceller_main.cpp
/// @brief The prewhitened canceller in the ratchet: the speech cascade, whose pitch search is the
/// cost the design's 10.1 measures, beside the plain predictor alone.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv):
//
//   catenae_icount_canceller_speech_f32  CATENAE_CANCELLER_KIND=0: speech_prewhitening<float, 16, 400, 1024>
//   catenae_icount_canceller_lpc_f32     1: lpc_prewhitening<float, 16, 1024>
//
// Each runs the Kalman canceller at hop 64 and four partitions, one reference and one microphone,
// for 32 hops of a noise reference and a microphone of its echo over a pulse train of period 160,
// voiced speech's shape. Its design is a constant: MuTap's feedback preset's core at 48 kHz and
// hop 64, and its prewhitening at MuTap's defaults, a window of 1024 frames and, for speech, lags of
// 32 to 400. The two differ by the pitch search and the long-term filter, so the speech scenario's
// count less the plain one's is what the search costs. A hop's first and last residual are folded
// into a checksum.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/canceller.h"
#include "catenae/compiler.h"

#ifndef CATENAE_CANCELLER_KIND
#define CATENAE_CANCELLER_KIND 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;
    constexpr int           k_hops      = 32;
    constexpr std::size_t   k_hop       = 64;


    /// `hash` with `value`'s bytes folded in, FNV-1a-64.
    template <typename T>
    std::uint64_t fold(std::uint64_t hash, T value) noexcept {
        std::array<unsigned char, sizeof(T)> bytes{};
        std::memcpy(bytes.data(), &value, sizeof(T));
        for (const unsigned char b : bytes) {
            hash ^= b;
            hash *= k_fnv_prime;
        }
        return hash;
    }


    /// The next word of a linear congruential sequence.
    std::uint32_t next(std::uint32_t& seed) noexcept {
        seed = seed * 1664525u + 1013904223u;
        return seed;
    }


#if CATENAE_CANCELLER_KIND == 0
    using whitening = catenae::speech_prewhitening<float, 16, 400, 1024>;
#elif CATENAE_CANCELLER_KIND == 1
    using whitening = catenae::lpc_prewhitening<float, 16, 1024>;
#else
#error "CATENAE_CANCELLER_KIND: 0 the speech cascade or 1 the plain predictor"
#endif

    using canceller = catenae::canceller<float, 1, 1, k_hop, 4, catenae::kalman, whitening>;


    /// MuTap's feedback preset's core at hop 64: A 0.9995, the near-end spectrum smoothed by 0.9,
    /// an initial uncertainty of 1 in every partition, no novelty discount, narrowband guard or
    /// rescue.
    constexpr catenae::canceller_numbers<float> core() noexcept {
        catenae::canceller_numbers<float> n{};
        n.transition          = 0.9995f;
        n.noise_smoothing     = 0.9f;
        n.initial_uncertainty = 1.0f;
        n.uncertainty_decay   = 1.0f;
        n.regularization      = 1e-12f;
        n.narrowband_hold     = 1u;
        n.adapt               = true;
        n.constrained         = true;
        n.converge_ratio      = 0.9f;
        n.converge_hold       = 20u;
        n.activity_ratio      = 16.0f;
        n.rescue_hold         = 24u;
        n.rescue_cooldown     = 375u;
        n.shadow_transition   = 0.999f;
        n.shadow_ratio        = 2.0f;
        n.shadow_hold         = 56u;
        return n;
    }


    /// MuTap's predictor at its defaults: order 16, a ridge of 1e-4, a window of 1024 frames, and
    /// for speech lags of 32 to 400, a largest gain of 0.9 and a voicing of 0.3.
    constexpr catenae::prewhitening_numbers<float> prewhitening() noexcept {
        return {16u,
                1e-4f,
                1024u,
                CATENAE_CANCELLER_KIND == 0 ? 32u : 0u,
                CATENAE_CANCELLER_KIND == 0 ? 400u : 0u,
                CATENAE_CANCELLER_KIND == 0 ? 0.9f : 0.0f,
                CATENAE_CANCELLER_KIND == 0 ? 0.3f : 0.0f,
                0.0f};
    }

    constexpr canceller::design_type k_design = canceller::design_type::from_table(core(), prewhitening());

    CATENAE_CONSTINIT canceller s_canceller{k_design};
    CATENAE_CONSTINIT canceller::state s_state{};
    CATENAE_CONSTINIT canceller::workspace s_workspace{};

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t                hash = k_fnv_basis;
    std::array<float, k_hop * 2> in{};
    std::array<float, k_hop * 3> out{};
    std::array<float, 8>         echo{};
    std::uint32_t                seed = 1;
    std::size_t                  at   = 0;
    s_canceller.reset(s_state);
    for (int h = 0; h < k_hops; ++h) {
        for (std::size_t i = 0; i < k_hop; ++i, ++at) {
            const float reference = static_cast<float>(static_cast<std::int32_t>(next(seed))) * (0.25f / 2147483648.0f);
            const float pulse     = (at % 160 == 0) ? 1.0f : 0.0f;
            echo[at % 8]          = reference;
            in[2 * i]             = reference;
            in[2 * i + 1]         = 0.5f * echo[(at + 1) % 8] + pulse;
        }
        static_cast<void>(s_canceller.run(s_state, s_workspace, in, out));
        hash = fold(fold(hash, out[1]), out[3 * (k_hop - 1) + 1]);
    }
    return hash;
}


int main() {
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
