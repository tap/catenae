/// @file oscillator_main.cpp
/// @brief The oscillator in the ratchet: each shape free, under a frequency control and synced to
/// a phasor, at 440 and 7040 Hz of 48 kHz, and the saw at twice the rate into `down2`.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv):
//
//   CATENAE_OSCILLATOR_KIND = shape + 4 mode + 12 pitch, the shape 0 saw, 1 pulse of width 0.3,
//   2 triangle, 3 sine; the mode 0 free, 1 under a frequency control, 2 synced; the pitch 0 for
//   440 Hz and 1 for 7040 Hz:
//
//   catenae_icount_oscillator_<shape>_<hz>_f32        free
//   catenae_icount_oscillator_<shape>_fm_<hz>_f32     a frequency control, a triangle of a
//                                                     semitone either way over 1024 frames
//   catenae_icount_oscillator_<shape>_sync_<hz>_f32   synced to a phasor at the pitch over 2.37,
//                                                     the phasor counted with it
//   catenae_icount_oscillator_twice_f32               24: the saw at 440 Hz of 96 kHz into
//                                                     down2<float, 2>, 64 frames out a buffer
//
// Each runs 1000 callbacks of 64 stereo frames, its designs constants, and folds the first and
// last value written each call into a checksum.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/emit.h"
#include "catenae/named.h"
#include "catenae/oscillator.h"
#include "catenae/phasor.h"
#include "catenae/resample.h"

#ifndef CATENAE_OSCILLATOR_KIND
#define CATENAE_OSCILLATOR_KIND 0
#endif

#if CATENAE_OSCILLATOR_KIND < 0 || CATENAE_OSCILLATOR_KIND > 24
#error "CATENAE_OSCILLATOR_KIND: shape + 4 mode + 12 pitch, from 0 to 23, or 24 for the saw at twice the rate"
#endif

/// The mode: 0 free, 1 under a frequency control, 2 synced, 3 the saw at twice the rate.
#define CATENAE_OSCILLATOR_MODE (CATENAE_OSCILLATOR_KIND == 24 ? 3 : (CATENAE_OSCILLATOR_KIND / 4) % 3)

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    /// `hash` with `value`'s bytes folded in, FNV-1a-64.
    template <typename T>
    std::uint64_t fold(std::uint64_t hash, const T& value) noexcept {
        std::array<unsigned char, sizeof(T)> bytes{};
        std::memcpy(bytes.data(), &value, sizeof(T));
        for (const unsigned char b : bytes) {
            hash ^= b;
            hash *= k_fnv_prime;
        }
        return hash;
    }

    constexpr int k_blocks = 1000;

    struct voice; // the name the controls are given by

#if CATENAE_OSCILLATOR_MODE == 3
    constexpr auto k_path =
        catenae::emit{catenae::oscillator<float, 2>{440.0 / 96000.0, 0.5f}} | catenae::down2<float, 2>{};
#else
    constexpr int    k_shape = CATENAE_OSCILLATOR_KIND % 4;
    constexpr int    k_mode  = CATENAE_OSCILLATOR_MODE;
    constexpr double k_hz    = CATENAE_OSCILLATOR_KIND >= 12 ? 7040.0 : 440.0;

    constexpr catenae::oscillator_shape k_shapes[] = {catenae::oscillator_shape::saw, catenae::oscillator_shape::pulse,
                                                      catenae::oscillator_shape::triangle,
                                                      catenae::oscillator_shape::sine};
    constexpr catenae::oscillator_control k_controls[] = {
        catenae::oscillator_control::none, catenae::oscillator_control::frequency, catenae::oscillator_control::sync};

    using oscillator_t = catenae::oscillator<float, 2, k_controls[k_mode]>;

    constexpr auto k_path = catenae::chain(catenae::name<voice>(catenae::emit{
        oscillator_t{catenae::oscillator_design<float>{k_shapes[k_shape], k_hz / 48000.0, 0.5f, 0.0, 0.3}}}));

#if CATENAE_OSCILLATOR_MODE == 2
    /// The sync source, at the pitch over 2.37.
    constexpr auto k_source = catenae::chain(catenae::emit{catenae::phasor<float>{k_hz / 2.37 / 48000.0}});

    CATENAE_CONSTINIT catenae::memory_of<decltype(k_source)> s_source{};
#elif CATENAE_OSCILLATOR_MODE == 1
    /// The frequency control: a triangle of a semitone either way about the pitch, 1024 frames.
    constexpr std::array<float, 1024> k_fm = [] {
        std::array<float, 1024> t{};
        constexpr float         centre = static_cast<float>(k_hz / 24000.0);
        for (std::size_t i = 0; i < t.size(); ++i) {
            const float x = static_cast<float>(i) / 256.0f;
            t[i]          = centre * (1.0f + 0.0595f * (i < 512 ? x - 1.0f : 3.0f - x));
        }
        return t;
    }();
#endif
#endif

    using path_t = decltype(k_path);

    CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t hash = k_fnv_basis;
    k_path.reset(s_memory.state);
#if CATENAE_OSCILLATOR_MODE == 3
    std::array<float, 128 * 2> in{};
    std::array<float, 64 * 2>  out{};
    for (int b = 0; b < k_blocks; ++b) {
        const std::size_t made = k_path.process(s_memory, in, out);
        hash                   = fold(fold(fold(hash, made), out[0]), out[out.size() - 1]);
    }
#else
    std::array<float, 64 * 2> block{};
#if CATENAE_OSCILLATOR_MODE == 2
    std::array<float, 64> source{};
    k_source.reset(s_source.state);
#endif
    for (int b = 0; b < k_blocks; ++b) {
#if CATENAE_OSCILLATOR_MODE == 0
        k_path.process(s_memory, block, block);
#elif CATENAE_OSCILLATOR_MODE == 1
        const catenae::span<const float> fm(k_fm.data() + 64 * static_cast<std::size_t>(b % 16), 64);
        k_path.process(s_memory, block, block, catenae::control<voice, catenae::unit::frequency>(fm));
#else
        k_source.process(s_source, source, source);
        k_path.process(s_memory, block, block, catenae::control<voice, catenae::unit::phase>(source));
#endif
        hash = fold(fold(hash, block[0]), block[block.size() - 1]);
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
