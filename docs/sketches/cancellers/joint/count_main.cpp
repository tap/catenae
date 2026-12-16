// The joint update's cost: a Kalman canceller (or, under COUNT_NLMS, an NLMS canceller) of one or
// two references and one microphone in float, its hops counted under QEMU as scripts/icount.py --report-only counts a workload that
// declares its brackets. COUNT_KIND 1 and 2 are the feedback preset behind the speech prewhitening
// at 48 kHz, hop 64 and 16 partitions, of one and of two references; 3 and 4 the echo preset at
// 16 kHz, hop 128 and 8 partitions, its novelty discount and narrowband guard on (the NLMS core's
// defaults there). Each runs 200
// hops of independent noises on the references, the microphone their sum through two short paths,
// and then counts 400 more, a bracket each. Built by CMakeLists.txt against the library (the
// diagonal form) and against joint.patch's copy. Throwaway evidence: nothing in the library builds
// on it.
//
// Copyright 2026 Timothy Place
#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/canceller.h"

namespace {

#if defined(COUNT_NLMS)
    using core_t = catenae::nlms;
#else
    using core_t = catenae::kalman;
#endif

#if COUNT_KIND == 1 || COUNT_KIND == 2
    constexpr std::size_t k_refs  = COUNT_KIND == 1 ? 1 : 2;
    constexpr std::size_t k_hop   = 64;
    constexpr std::size_t k_parts = 16;
    constexpr float       k_rate  = 48000.0f;
    using stage_t = catenae::canceller<float, k_refs, 1, k_hop, k_parts, core_t,
                                       catenae::speech_prewhitening<float, 16, 400, 1024>, catenae::no_guard, 0>;

    stage_t made() {
        return stage_t::from_spec(stage_t::spec_type::feedback(k_rate, k_hop)).value();
    }
#else
    constexpr std::size_t k_refs  = COUNT_KIND == 3 ? 1 : 2;
    constexpr std::size_t k_hop   = 128;
    constexpr std::size_t k_parts = 8;
    constexpr float       k_rate  = 16000.0f;
    using stage_t                 = catenae::canceller<float, k_refs, 1, k_hop, k_parts, core_t>;

    stage_t made() {
#if defined(COUNT_NLMS)
        return stage_t::from_spec(stage_t::spec_type::defaults(k_rate)).value();
#else
        return stage_t::from_spec(stage_t::spec_type::echo(k_rate)).value();
#endif
    }
#endif

    constexpr std::size_t k_in  = k_refs + 1;
    constexpr std::size_t k_out = k_refs + 2;

    stage_t::state     s_state;
    stage_t::workspace s_workspace;

    std::array<float, k_in * k_hop>  s_in{};
    std::array<float, k_out * k_hop> s_out{};
    std::array<float, 16 * k_refs>   s_path{};
    std::array<float, 16 * k_refs>   s_past{};
    std::uint32_t                    s_seed = 1;

    float noise() noexcept {
        s_seed = s_seed * 1664525u + 1013904223u;
        return static_cast<float>(s_seed / 256u) / 16777216.0f - 0.5f;
    }

    /// One hop's frames: each reference its own noise, the microphone their sum through 16 taps
    /// each and a faint noise of its own.
    void frames() noexcept {
        for (std::size_t i = 0; i < k_hop; ++i) {
            float y = 0.0f;
            for (std::size_t r = 0; r < k_refs; ++r) {
                const float x = noise();
                for (std::size_t k = 15; k > 0; --k) {
                    s_past[r * 16 + k] = s_past[r * 16 + k - 1];
                }
                s_past[r * 16] = x;
                for (std::size_t k = 0; k < 16; ++k) {
                    y += s_path[r * 16 + k] * s_past[r * 16 + k];
                }
                s_in[i * k_in + r] = x;
            }
            s_in[i * k_in + k_refs] = y + 1e-3f * noise();
        }
    }

} // namespace


int main() {
    for (std::size_t k = 0; k < s_path.size(); ++k) {
        s_path[k] = noise() * 0.5f / static_cast<float>(1 + k % 16);
    }
    const stage_t c = made();
    c.reset(s_state);
    constexpr int k_warm  = 200;
    constexpr int k_count = 400;
    std::uint32_t hash    = 2166136261u;
    for (int hop = 0; hop < k_warm + k_count; ++hop) {
        frames();
        const bool counted = hop >= k_warm;
        if (counted) {
            catenae_call_begin();
        }
        c.run(s_state, s_workspace, catenae::span<const float>(s_in.data(), s_in.size()),
              catenae::span<float>(s_out.data(), s_out.size()));
        if (counted) {
            catenae_call_end();
        }
        std::uint32_t bits = 0;
        std::memcpy(&bits, &s_out[k_refs], sizeof bits);
        hash = (hash ^ bits) * 16777619u;
    }
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 " brackets=%d\n", hash, k_count);
    return 0;
}
