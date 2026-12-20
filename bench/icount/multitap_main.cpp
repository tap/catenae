/// @file multitap_main.cpp
/// @brief The multitap in the ratchet: eight taps at rest and gliding in each read, eight taking up
/// new times every buffer, and the worst single call of its designer.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv). Each but the
// last runs 1000 buffers of 64 frames of mono float noise through a multitap<float, 1, 8, Read>
// as a chain of one, its line a backing for a longest time of 9600 frames, tap t at 560 (t + 1)
// frames and 0.37 (0 for a truncated read), and folds the first and last value written each buffer
// into a checksum:
//
//   catenae_icount_multitap_truncated_f32        CATENAE_MULTITAP_KIND=0: every tap at rest
//   catenae_icount_multitap_linear_f32           1: at rest
//   catenae_icount_multitap_hermite_f32          2: at rest
//   catenae_icount_multitap_glide_truncated_f32  3: every tap gliding to 97 frames less over 48000
//                                                frames, set before the first buffer: the glide
//                                                lasts past the run
//   catenae_icount_multitap_glide_linear_f32     4: the same
//   catenae_icount_multitap_glide_hermite_f32    5: the same
//   catenae_icount_multitap_retime_f32           6: Hermite, a design before every buffer that gives
//                                                every tap a new time, 97 frames less and back, at
//                                                a glide of 48000 frames, each taken up in the count
//   catenae_icount_callmax_design_multitap       7: multitap_design<float, 8, hermite>::from_spec()
//                                                at the glides 0, 480, 4800, 48000 and 2^20, each
//                                                bracketed by tools/probe/call_marker.h's markers:
//                                                the worst single call (QEMU keys only)

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/catenae.h"
#include "catenae/compiler.h"

#ifndef CATENAE_MULTITAP_KIND
#define CATENAE_MULTITAP_KIND 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;
    constexpr std::size_t   k_taps      = 8;
    constexpr int           k_mode      = CATENAE_MULTITAP_KIND;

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

    constexpr catenae::delay_read k_read     = (k_mode == 0 || k_mode == 3)   ? catenae::delay_read::truncated
                                               : (k_mode == 1 || k_mode == 4) ? catenae::delay_read::linear
                                                                              : catenae::delay_read::hermite;
    constexpr float               k_fraction = k_read == catenae::delay_read::truncated ? 0.0f : 0.37f;
    constexpr std::uint32_t       k_glide    = k_mode >= 3 ? 48000u : 0u;

    using taps_type = catenae::multitap<float, 1, k_taps, k_read>;
    using spec_type = catenae::multitap_spec<float, k_taps>;

    /// Tap t at 560 (t + 1) frames, less `less`.
    constexpr spec_type spec_of(std::uint32_t less) noexcept {
        spec_type s{};
        for (std::size_t t = 0; t < k_taps; ++t) {
            s.taps[t] = {static_cast<std::uint32_t>(560u * (t + 1u)) - less, k_fraction};
        }
        s.longest_frames = 9600;
        s.glide_frames   = k_glide;
        return s;
    }

#if CATENAE_MULTITAP_KIND <= 6
    constexpr int         k_blocks = 1000;
    constexpr std::size_t k_frames = 64;

    /// A noise value on [-0.25, 0.25).
    constexpr float noise_value(std::uint32_t seed) noexcept {
        return 0.25f * (static_cast<float>(seed >> 8) / 8388608.0f - 1.0f);
    }

    CATENAE_CONSTINIT catenae::memory_of<catenae::chain<taps_type>> s_memory{};
    CATENAE_CONSTINIT std::array<float, catenae::line_frames_for<k_read>(9600u + 63u)> s_line{};
#endif

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t hash = k_fnv_basis;
#if CATENAE_MULTITAP_KIND <= 6
    // The designs are made at run time, by the compiled glide's designer, as a host makes them.
    const auto rest  = *taps_type::design_type::from_spec(spec_of(0));
    const auto moved = *taps_type::design_type::from_spec(spec_of(97));
    auto       path  = catenae::chain(taps_type(rest));
    path.reset(s_memory, catenae::backing<taps_type>(s_line));
    if constexpr (k_mode >= 3 && k_mode <= 5) {
        catenae::apply_design<taps_type>(path, moved);
    }
    std::array<float, k_frames>          in{};
    std::array<float, k_frames * k_taps> out{};
    std::uint32_t                        seed = 1;
    for (int b = 0; b < k_blocks; ++b) {
        if constexpr (k_mode == 6) {
            catenae::apply_design<taps_type>(path, (b % 2) == 0 ? moved : rest);
        }
        for (float& v : in) {
            seed = seed * 1664525u + 1013904223u;
            v    = noise_value(seed);
        }
        path.process(s_memory, in, out);
        hash = fold(fold(hash, out[0]), out[out.size() - 1]);
    }
#else
    for (const std::uint32_t g : {0u, 480u, 4800u, 48000u, 1u << 20u}) {
        spec_type                    s = spec_of(0);
        const volatile std::uint32_t v = g; // read at run time: the designer is not folded away
        s.glide_frames                 = v;
        catenae_call_begin();
        const auto d = catenae::multitap_design<float, k_taps, catenae::delay_read::hermite>::from_spec(s);
        catenae_call_end();
        hash = d ? fold(fold(hash, d->glide().decay), d->glide().pull) : hash;
    }
#endif
    return hash;
}


int main() {
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
