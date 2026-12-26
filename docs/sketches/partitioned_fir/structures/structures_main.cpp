// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/structures): the workloads the structures are counted
// by, one a binary, chosen at compile time (bare-metal targets have no argv), in the form of
// ../pfir_main.cpp and ../third/pfir3_main.cpp, whose noise, responses and checksum they are. Every
// workload is float and two channels in and out. Each callback is one call of
// catenae_host_counted(), which holds tools/probe/call_marker.h's two markers around the callback's
// work and nothing else. The callbacks counted are ST_COUNTED frames of them, whole hops, after
// P + 2 hops that are not counted. The noise, the designs, a design's set_design() and the checksum
// are outside the count.
//
//   ST_KIND    0 P0 (third/partitioned_fir_sketch3.h, Spread 0)     1 products_kept
//              2 padded, the tail samples     3 padded, the tail bins
//              4 strided<ST_M>                5 along<ST_M>
//   ST_HOP     frames a hop      ST_TAPS   taps a path's response     ST_CALL  frames a callback
//   ST_PATHS   2, each channel's own, or 4      ST_COUNTED  4,096 unless it is given
//   ST_SET     0 no design is set; 1: before each counted hop's first callback the other of two is
//   ST_FADE    0 the stage steps; 1 it fades
//   ST_BIG     1: the tables and the ring in .bss.pfir_big, which the first sketch's
//              linker fragment places in memory the tree's linker scripts leave unused

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "structures.h"

#ifndef ST_COUNTED
#define ST_COUNTED 4096
#endif

#if ST_BIG
#define ST_BIG_STORAGE __attribute__((section(".bss.pfir_big")))
#else
#define ST_BIG_STORAGE
#endif

extern "C" void catenae_host_counted() noexcept;

namespace {

    constexpr std::size_t k_hop    = ST_HOP;
    constexpr std::size_t k_taps   = ST_TAPS;
    constexpr std::size_t k_call   = ST_CALL;
    constexpr std::size_t k_stride = 997; // a path's response starts this far after the last's
    constexpr auto        k_change = ST_FADE ? structures::change::fade : structures::change::step;

#if ST_KIND == 0
    using stage_t = sketch3::partitioned_fir<float, 2, 2, k_hop, 0, k_change>;
#elif ST_KIND == 1
    using stage_t = structures::stage<structures::products_kept<float, 2, 2, k_hop, k_change>>;
#elif ST_KIND == 2
    using stage_t = structures::stage<structures::padded<float, 2, 2, k_hop, k_change>>;
#elif ST_KIND == 3
    using stage_t = structures::stage<
        structures::padded<float, 2, 2, k_hop, k_change, structures::tail_as::bins>>;
#elif ST_KIND == 4
    using stage_t = structures::stage<structures::strided<float, 2, 2, k_hop, ST_M, k_change>>;
#else
    using stage_t = structures::stage<structures::along<float, 2, 2, k_hop, ST_M, k_change>>;
#endif
    using design_t = stage_t::design_type;
    using bin_t    = stage_t::bin_type;

    constexpr std::size_t k_most    = design_t::partitions_for(k_taps);
    constexpr std::size_t k_counted = ST_COUNTED;                              // frames counted
    constexpr std::size_t k_fill = ((k_taps + k_hop - 1) / k_hop + 2) * k_hop; // frames before them

    static_assert(k_hop % k_call == 0 && k_counted % k_hop == 0,
                  "whole callbacks a hop, whole hops counted");

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;

    std::uint32_t g_seed = 12345u;

    float noise() noexcept {
        g_seed = g_seed * 1664525u + 1013904223u;
        return (static_cast<float>(g_seed >> 8) * (1.0f / 8388608.0f) - 1.0f) * 0.5f;
    }

    void mix_in(std::uint64_t& hash, float v) noexcept {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &v, sizeof bits);
        for (int i = 0; i < 4; ++i) {
            hash ^= (bits >> (8 * i)) & 0xFFu;
            hash *= 1099511628211ull;
        }
    }

    // The first sketch's responses: noise falling about 60 dB over the taps.
    CATENAE_CONSTINIT std::array<float, k_taps + 3 * k_stride> s_taps{};

    void make_taps() noexcept {
        const float   fall  = 1.0f - 6.9078f / static_cast<float>(k_taps);
        float         level = 4.0f / static_cast<float>(k_hop);
        std::uint32_t seed  = 2463534242u;
        for (float& v : s_taps) {
            seed ^= seed << 13u;
            seed ^= seed >> 17u;
            seed ^= seed << 5u;
            v = (static_cast<float>(seed >> 8) * (1.0f / 8388608.0f) - 1.0f) * level;
            level *= fall;
        }
    }

    constexpr std::array<std::size_t, 4> k_lengths = {
        {k_taps, ST_PATHS == 4 ? k_taps : 0, ST_PATHS == 4 ? k_taps : 0, k_taps}};

    ST_BIG_STORAGE bin_t s_table[ST_SET ? 2 : 1][design_t::table_size_for(k_lengths)];
#if ST_KIND == 0
    ST_BIG_STORAGE bin_t s_ring[stage_t::backing_size_for(k_most)];
#else
    ST_BIG_STORAGE bin_t s_ring[stage_t::structure::backing_size_for(k_most)];
#endif
    CATENAE_CONSTINIT stage_t::state s_state{};
    CATENAE_CONSTINIT stage_t::workspace s_ws{};
    stage_t*                             g_stage = nullptr;

    CATENAE_CONSTINIT std::array<float, k_call * 2> s_in{};
    CATENAE_CONSTINIT std::array<float, k_hop * 2> s_out{};
    std::size_t                                    g_values = 0; // what the last callback wrote

// P0, A and B read P0's design, by the designer in double: the first sketch's table, and so its
// checksum. C and S1 have a designer of their own, in float.
#if ST_KIND <= 3
    CATENAE_CONSTINIT std::array<catenae::complex<double>, design_t::double_workspace_size>
                      s_work{};

    design_t made(const design_t::spec_type& spec, catenae::span<bin_t> table) noexcept {
        return design_t::from_spec_double(
                   spec, table,
                   catenae::span<catenae::complex<double>, design_t::double_workspace_size>(s_work))
            .value();
    }
#else
    CATENAE_CONSTINIT std::array<bin_t, design_t::scratch_size + 1> s_work{};

    design_t made(const design_t::spec_type& spec, catenae::span<bin_t> table) noexcept {
        return design_t::from_spec(
                   spec, table,
                   catenae::span<bin_t>(s_work).template first<design_t::scratch_size>())
            .value();
    }
#endif

    /// Table `which`'s design: every path's response, the second's the first's in the other order.
    design_t design(std::size_t which) noexcept {
        design_t::spec_type spec{};
        for (std::size_t path = 0; path < 4; ++path) {
            const std::size_t from = which == 0 ? path : 3u - path;
            spec.responses[path] =
                catenae::span<const float>(s_taps.data() + from * k_stride, k_lengths[path]);
        }
        spec.most_partitions = static_cast<std::uint32_t>(k_most);
        return made(spec, catenae::span<bin_t>(s_table[which]));
    }

    std::size_t callback() noexcept {
        return g_stage->run(s_state, s_ws, catenae::span<const float>(s_in),
                            catenae::span<float>(s_out))
               * 2;
    }

} // namespace


// The counted region: the plugin's two markers, and callgrind's --toggle-collect and --dump-after.
extern "C" CATENAE_PROBE_NOINLINE void catenae_host_counted() noexcept {
    catenae_call_begin();
    g_values = callback();
    catenae_call_end();
}


int main() {
    std::uint64_t hash = k_fnv_basis;
    make_taps();
#if ST_SET
    const design_t designs[2] = {design(0), design(1)};
#else
    const design_t designs[1] = {design(0)};
#endif
    stage_t stage(designs[0]);
    stage.reset(s_state, catenae::span<bin_t>(s_ring));
    g_stage = &stage;
    for (std::size_t n = 0; n < k_fill / k_call; ++n) {
        for (float& v : s_in) {
            v = noise();
        }
        g_values = callback();
    }
    for (std::size_t call = 0; call < k_counted / k_call; ++call) {
        for (float& v : s_in) {
            v = noise();
        }
#if ST_SET
        if (call % (k_hop / k_call) == 0) {
            stage.set_design(designs[(call / (k_hop / k_call) + 1) % 2]);
        }
#endif
        catenae_host_counted();
        for (std::size_t n = 0; n < g_values; ++n) {
            mix_in(hash, s_out[n]);
        }
    }
    const auto              high       = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto              low        = static_cast<std::uint32_t>(hash % 4294967296ull);
    constexpr std::uint32_t k_bytes[4] = {sizeof s_ring, sizeof s_table[0], sizeof s_state,
                                          sizeof s_ws};
    std::printf("CATENAE_BYTES ring=%" PRIu32 " table=%" PRIu32 " state=%" PRIu32
                " workspace=%" PRIu32 "\n",
                k_bytes[0], k_bytes[1], k_bytes[2], k_bytes[3]);
    std::printf("CATENAE_ICOUNT_DONE ok=%d checksum=%08" PRIx32 "%08" PRIx32 "\n",
                hash != k_fnv_basis ? 1 : 0, high, low);
    return 0;
}
