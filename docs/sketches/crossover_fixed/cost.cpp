// Copyright 2026 Timothy Place

/// @file cost.cpp
/// @brief The crossover in Q4.27 counted as bench/icount/crossover_main.cpp counts the float one: 1000 buffers
/// of 64 frames of noise, the same corners.
///
/// Throwaway (docs/sketches/crossover_fixed). COST_KIND: 0 the static form, 1 the moving one at rest, 2 the
/// moving one with a design before every buffer, a third of an octave up and back over the buffer's 64 frames;
/// COST_QUOTIENT=1 forms every a1 of a ramp by the quotient; SKETCH_PLAIN_NODES=1 forms a high-pass's and an
/// all-pass's node in plain integers; COST_SUM=1 adds the band sum.

#include <array>
#include <cinttypes>
#include <cstdio>

#include "call_marker.h"
#include "kernel.h"

#ifndef COST_KIND
#define COST_KIND 0
#endif
#ifndef COST_QUOTIENT
#define COST_QUOTIENT 0
#endif
#ifndef COST_SUM
#define COST_SUM 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;

namespace {

    constexpr int         k_buffers  = 1000;
    constexpr std::size_t k_frames   = 64;
    constexpr std::size_t k_channels = COST_CH;
    constexpr std::size_t k_bands    = COST_BANDS;
    constexpr std::size_t k_order    = COST_ORDER;

    using stage = sketch::moving<k_channels, k_bands, k_order, COST_QUOTIENT != 0>;

    // Evenly spaced in the logarithm from 100 Hz to 8 kHz at 48 kHz, two bands at 1 kHz: tan(pi f) in Q5.26.
    constexpr std::array<std::int32_t, 9> k_g = {COST_G};
    constexpr std::array<std::int32_t, 9> k_up = {COST_UP};

    constexpr stage at(const std::array<std::int32_t, 9>& from) noexcept {
        typename stage::kernel::gs_type g{};
        for (std::size_t s = 0; s < g.size(); ++s) {
            g[s] = from[s];
        }
        return stage::of(g, k_frames);
    }

    constexpr stage k_stage = at(k_g);
#if COST_KIND == 2
    constexpr stage k_third_up = at(k_up);
#endif

    stage                                                               s_stage = k_stage;
    stage::state                                                        s_state;
    std::array<std::int32_t, k_frames * k_channels>                     s_in;
    std::array<std::int32_t, k_frames * k_channels * k_bands>           s_out;
#if COST_SUM
    std::array<std::int32_t, k_frames * k_channels>                     s_sum;
#endif

    CATENAE_PROBE_NOINLINE void fill(std::uint32_t& seed) noexcept {
        std::uint32_t next = seed;
        for (std::int32_t& v : s_in) {
            next = next * 1664525u + 1013904223u;
            v    = static_cast<std::int32_t>(next >> 5u) - 67108864;
        }
        seed = next;
    }

    // Out of line, as a chain's process() is to the ratchet's own workloads.
    CATENAE_PROBE_NOINLINE void process() noexcept {
#if COST_KIND == 0
        stage::kernel::template rest<k_channels>(s_stage.words, s_state.ic, s_in.data(), s_out.data(), k_frames);
#else
        s_stage.run(s_state, s_in.data(), s_out.data(), k_frames);
#endif
#if COST_SUM
        sketch::sum_bands<k_channels, k_bands>(s_out.data(), s_sum.data(), k_frames);
#endif
    }

} // namespace

extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t hash = 14695981039346656037ull;
    std::uint32_t seed = 1;
    for (int buffer = 0; buffer < k_buffers; ++buffer) {
        fill(seed);
#if COST_KIND == 2
        s_stage = buffer % 2 == 0 ? k_third_up : k_stage;
#endif
        process();
#if COST_SUM
        const auto& out = s_sum;
#else
        const auto& out = s_out;
#endif
        for (const std::size_t i : {std::size_t{0}, out.size() - 1}) {
            hash ^= static_cast<std::uint32_t>(out[i]);
            hash *= 1099511628211ull;
        }
    }
    return hash;
}

int main() {
    s_stage.reset(s_state);
    const std::uint64_t hash = catenae_host_counted();
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", static_cast<std::uint32_t>(hash >> 32u),
                static_cast<std::uint32_t>(hash));
    return 0;
}
