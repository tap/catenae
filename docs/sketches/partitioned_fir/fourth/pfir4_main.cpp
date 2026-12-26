// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/fourth): the counted workloads, one a binary, chosen at
// compile time (bare-metal targets have no argv), in the form of ../structures/structures_main.cpp,
// whose noise, responses and checksum they are. Float. Each callback is one call of
// catenae_host_counted(), which holds tools/probe/call_marker.h's two markers around the callback's
// work and nothing else. Counted: whole hops, 4,096 frames of them or one hop where it is longer,
// after enough to fill the ring. The noise, the designs, a design's set_design() and the checksum
// are outside the count, but in F4_KIND 2.
//
//   F4_KIND    0 the stage; 1 catenae::fft_fir_any, one response over every channel; 2 the designer
//   F4_CH      channels in and out       F4_PATHS  1 or 2, each channel's own; or 4, two by two
//   F4_HOP     frames a hop              F4_TAPS   taps a path's response
//   F4_CALL    frames a callback         F4_ORDER  a sketch4::sum_order
//   F4_FIRST   1: a design is taken up at a hop's first frame; 0: by the hop that completes next
//   F4_SET     0: none is set; n: before callback n - 1 of each counted hop the other of two is
//   F4_FADE    1: the stage fades
//   F4_BIG     1: tables, rings and long states in .bss.pfir_big (../pfir_big_*.ld)

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "catenae/fft_fir.h"
#include "partitioned_fir_sketch4.h"

#if F4_BIG
#define F4_BIG_STORAGE __attribute__((section(".bss.pfir_big")))
#else
#define F4_BIG_STORAGE
#endif

extern "C" void catenae_host_counted() noexcept;

namespace {

    constexpr std::size_t k_ch     = F4_CH;
    constexpr std::size_t k_hop    = F4_HOP;
    constexpr std::size_t k_taps   = F4_TAPS;
    constexpr std::size_t k_call   = F4_CALL;
    constexpr std::size_t k_calls  = k_hop / k_call; // a hop
    constexpr std::size_t k_paths  = k_ch * k_ch;
    constexpr std::size_t k_stride = 997; // a path's response starts this far after the last's
    constexpr std::size_t k_count  = k_hop > 4096 ? k_hop : 4096;
    constexpr std::size_t k_fill   = ((k_taps + k_hop - 1) / k_hop + 2) * k_hop;

    static_assert(k_hop % k_call == 0 && k_count % k_hop == 0, "whole callbacks and hops");

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;

    std::uint32_t g_seed = 12345u;

    // What the designer's workload does not use is [[maybe_unused]].
    [[maybe_unused]] float noise() noexcept {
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
    F4_BIG_STORAGE float s_taps[k_taps + 3 * k_stride];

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

    [[maybe_unused]] CATENAE_CONSTINIT std::array<float, k_call * k_ch> s_in{};
    [[maybe_unused]] F4_BIG_STORAGE float                               s_out[k_hop * k_ch];
    std::size_t g_values = 0; // what the last callback wrote

#if F4_KIND == 1

    using fir_t    = catenae::fir_design<float, k_taps, catenae::fir_phase::any>;
    using design_t = catenae::fft_fir_design<float, k_taps, k_hop, catenae::fir_phase::any>;
    using stage_t  = catenae::fft_fir<float, k_ch, k_taps, k_hop, catenae::fir_phase::any>;

    F4_BIG_STORAGE fir_t::table_type s_held;
    F4_BIG_STORAGE design_t::table_type s_table[1];
    F4_BIG_STORAGE std::array<catenae::complex<double>, design_t::workspace_size> s_work;
    CATENAE_CONSTINIT std::uint32_t s_ring[1]{};

    design_t design(std::size_t) noexcept {
        for (std::size_t n = 0; n < k_taps; ++n) {
            s_held[n] = s_taps[n];
        }
        return design_t::from_taps(fir_t::from_table(s_held, catenae::stage_latency{0.0f, 0.0f}),
                                   s_table[0], s_work)
            .value();
    }

#else

    using stage_t = sketch4::partitioned_fir<
        float, k_ch, k_ch, k_hop, F4_FADE ? sketch4::change::fade : sketch4::change::step,
        F4_FIRST ? sketch4::take_up::first_frame : sketch4::take_up::next_hop,
        sketch4::sum_order::F4_ORDER>;
    using design_t = stage_t::design_type;
    using bin_t    = stage_t::bin_type;

    constexpr std::array<std::size_t, k_paths> lengths() noexcept {
        std::array<std::size_t, k_paths> n{};
        for (std::size_t p = 0; p < k_paths; ++p) {
            n[p] = F4_PATHS == k_paths || p % (k_ch + 1) == 0 ? k_taps : 0;
        }
        return n;
    }

    F4_BIG_STORAGE bin_t s_table[F4_SET ? 2 : 1][design_t::table_size_for(lengths())];
    F4_BIG_STORAGE bin_t s_ring[stage_t::backing_size_for(k_taps)];

    /// Table `which`'s design: every path's response, the second's the first's in the other order.
    design_t::spec_type spec(std::size_t which) noexcept {
        design_t::spec_type s{};
        for (std::size_t path = 0; path < k_paths; ++path) {
            const std::size_t from = which == 0 ? path : 3u - path;
            s.responses[path] =
                catenae::span<const float>(s_taps + from * k_stride, lengths()[path]);
        }
        s.longest_taps = k_taps;
        return s;
    }

    [[maybe_unused]] design_t design(std::size_t which) noexcept {
        return design_t::from_spec(spec(which), catenae::span<bin_t>(s_table[which])).value();
    }

#endif

    F4_BIG_STORAGE stage_t::state s_state;
    F4_BIG_STORAGE stage_t::workspace s_ws;
    [[maybe_unused]] stage_t*         g_stage = nullptr;

#if F4_KIND == 2
    design_t::spec_type g_spec;

    std::size_t callback() noexcept {
        const auto made = design_t::from_spec(g_spec, catenae::span<bin_t>(s_table[0]));
        return made.has_value() ? 1u : 0u;
    }
#else
    std::size_t callback() noexcept {
        return g_stage->run(s_state, s_ws, catenae::span<const float>(s_in),
                            catenae::span<float>(s_out))
               * k_ch;
    }
#endif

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
#if F4_KIND == 2
    g_spec = spec(0);
    catenae_host_counted();
    for (const bin_t& v : s_table[0]) {
        mix_in(hash, v.re);
        mix_in(hash, v.im);
    }
#else
#if F4_SET
    const design_t designs[2] = {design(0), design(1)};
#else
    const design_t designs[1] = {design(0)};
#endif
    stage_t stage(designs[0]);
#if F4_KIND == 0
    stage.reset(s_state, catenae::span<bin_t>(s_ring));
#else
    s_state = stage_t::state{};
#endif
    g_stage = &stage;
    for (std::size_t n = 0; n < k_fill / k_call; ++n) {
        for (float& v : s_in) {
            v = noise();
        }
        g_values = callback();
    }
    for (std::size_t call = 0; call < k_count / k_call; ++call) {
        for (float& v : s_in) {
            v = noise();
        }
#if F4_SET
        if (call % k_calls == F4_SET - 1) {
            stage.set_design(designs[(call / k_calls + 1) % 2]);
        }
#endif
        catenae_host_counted();
        for (std::size_t n = 0; n < g_values; ++n) {
            mix_in(hash, s_out[n]);
        }
    }
#endif
    const auto              high       = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto              low        = static_cast<std::uint32_t>(hash % 4294967296ull);
    constexpr std::uint32_t k_bytes[5] = {sizeof s_ring, sizeof s_table[0], sizeof s_state,
                                          sizeof s_ws, sizeof(stage_t)};
    std::printf("CATENAE_BYTES ring=%" PRIu32 " table=%" PRIu32 " state=%" PRIu32
                " workspace=%" PRIu32 " configuration=%" PRIu32 "\n",
                k_bytes[0], k_bytes[1], k_bytes[2], k_bytes[3], k_bytes[4]);
    std::printf("CATENAE_ICOUNT_DONE ok=%d checksum=%08" PRIx32 "%08" PRIx32 "\n",
                hash != k_fnv_basis ? 1 : 0, high, low);
    return 0;
}
