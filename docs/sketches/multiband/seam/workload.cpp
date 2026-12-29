// Copyright 2026 Timothy Place

/// @file workload.cpp
/// @brief The seam's two counted rows, and the form a part's workload takes (../README.md).
///
/// Throwaway (docs/sketches/multiband). One scenario a binary, chosen at compile time, as the
/// ratchet's are (bare-metal targets have no argv):
///
///   sketch_icount_seam_two_pole_f32   SKETCH_SEAM_SVF=0: 1000 buffers of 64 mono frames through
///                                     four second-order sections by sketch::two_pole_tick, each
///                                     section's low node the next one's input: the Butterworth
///                                     low-pass of order 8 at 0.1 of the rate
///   sketch_icount_seam_svf_f32        SKETCH_SEAM_SVF=1: the same frames through
///                                     catenae::svf<float, 1, 4> of that design
///
/// The words are constants: `g` is the fit's, sketch::g_fit(0.1f), in both rows, so neither calls
/// the maths library. Each prints a checksum of the frames written; the two differ by nothing but
/// the sign of a zero, which no frame here has, so the checksums are one.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/svf.h"
#include "sketch/nodes.h"

#ifndef SKETCH_SEAM_SVF
#define SKETCH_SEAM_SVF 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr int           k_buffers   = 1000;
    constexpr std::size_t   k_frames    = 64;
    constexpr std::size_t   k_sections  = 4;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    constexpr float k_g = sketch::g_fit(0.1f);

    /// The Butterworth low-pass of order 8 at that corner: each section's `k`.
    constexpr std::array<float, k_sections> k_k = {
        sketch::butterworth_k<float>(8, 0), sketch::butterworth_k<float>(8, 1), sketch::butterworth_k<float>(8, 2),
        sketch::butterworth_k<float>(8, 3)};

#if SKETCH_SEAM_SVF
    using design = catenae::svf_design<float, k_sections>;

    constexpr design::table_type rows() noexcept {
        design::table_type out{};
        for (std::size_t s = 0; s < k_sections; ++s) {
            out[s] = {k_g, k_k[s], 0.0f, 0.0f, 1.0f};
        }
        return out;
    }

    // The numbers beside the rows are nothing this workload reads.
    constexpr design k_design = design::from_table(rows(), {8.0f, 8.0f, 1600, 210, 1.0e-33f}, 0);

    auto s_path  = catenae::chain(catenae::svf<float, 1, k_sections>{k_design});
    using path_t = decltype(s_path);

    CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};
#else
    constexpr std::array<sketch::pair<float>, k_sections> k_derived = {
        sketch::two_pole_derived(k_g, k_k[0]), sketch::two_pole_derived(k_g, k_k[1]),
        sketch::two_pole_derived(k_g, k_k[2]), sketch::two_pole_derived(k_g, k_k[3])};

    std::array<sketch::pair<float>, k_sections> s_ic{};
#endif

} // namespace


extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::array<float, k_frames> in{};
    std::array<float, k_frames> out{};
    std::uint64_t               hash = k_fnv_basis;
    std::uint32_t               seed = 1;
    for (int buffer = 0; buffer < k_buffers; ++buffer) {
        for (float& v : in) {
            seed = seed * 1664525u + 1013904223u;
            v    = static_cast<float>(seed / 256u) / 16777216.0f - 0.5f;
        }
#if SKETCH_SEAM_SVF
        s_path.process(s_memory, in, out);
#else
        for (std::size_t i = 0; i < k_frames; ++i) {
            float v = in[i];
            for (std::size_t s = 0; s < k_sections; ++s) {
                v = sketch::two_pole_tick(k_g, k_k[s], k_derived[s], s_ic[s], v).low;
            }
            out[i] = v;
        }
#endif
        for (const std::size_t at : {std::size_t{0}, out.size() - 1}) {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &out[at], sizeof(float));
            hash ^= bits;
            hash *= k_fnv_prime;
        }
    }
    return hash;
}


int main() {
#if SKETCH_SEAM_SVF
    s_path.reset(s_memory.state);
#endif
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
