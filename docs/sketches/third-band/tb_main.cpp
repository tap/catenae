// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/third-band, E8 and E9): one workload a binary, after the ratchet's
// bench/icount/converters_main.cpp. It runs TB_SCENARIO's stage or chain (scenarios.h), stereo, 200
// calls from rest, each call between tools/probe/call_marker.h's markers, so the counting plugin
// reports the instructions of the calls alone and not the input's generator.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/guard_band.h"
#include "catenae/iir_halfband.h"
#include "catenae/iir_thirdband.h"
#include "catenae/resample.h"
#include "catenae/stage_traits.h"
#include "thirdband_skeleton.h"

namespace {

#include "scenarios.h"

    constexpr int           k_blocks    = 200;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    constexpr stage_t k_stage{};
    using value                 = typename stage_t::input_port::value_type;
    constexpr std::size_t k_out = stage_t::max_outputs_for(k_frames);

    CATENAE_CONSTINIT catenae::state_of<stage_t> s_state{};
    CATENAE_CONSTINIT catenae::workspace_of<stage_t> s_work{};

    std::array<value, k_frames * 2> s_in{};
    std::array<value, k_out * 2>    s_out{};

    /// A value from 24 random bits, about -0.5 to 0.5 of full scale (the ratchet's).
    value sample(std::uint32_t bits) noexcept {
        if constexpr (std::is_same<value, std::int16_t>::value) {
            return static_cast<std::int16_t>(static_cast<std::int32_t>(bits >> 9) - 16384);
        }
        else {
            return static_cast<value>(static_cast<float>(bits) / 16777216.0f - 0.5f);
        }
    }

} // namespace


int main() {
    std::uint64_t hash = k_fnv_basis;
    std::uint32_t seed = 1;
    for (int block = 0; block < k_blocks; ++block) {
        for (value& v : s_in) {
            seed = seed * 1664525u + 1013904223u;
            v    = sample(seed / 256u);
        }
        catenae_call_begin();
        const std::size_t made =
            k_stage.run(s_state, s_work, catenae::span<const value>(s_in), catenae::span<value>(s_out));
        catenae_call_end();
        for (const std::size_t at : {std::size_t{0}, made * 2 - 1}) {
            std::uint64_t bits = 0;
            std::memcpy(&bits, &s_out[at], sizeof s_out[at]);
            hash ^= bits;
            hash *= k_fnv_prime;
        }
    }
    const auto high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
